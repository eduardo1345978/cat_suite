// Headless VST3 host test for the Cat Suite.
// Loads the built .vst3 bundles (exactly what Cubase loads), feeds MIDI with a
// 120 BPM 4/4 transport and checks timing, routing, MPE output and note balance.

// Cats that became a section of another Cat (Shared/Source/MergedCat.h) are only built with CAT_BUILD_RETIRED
#ifndef TALKCAT_VST3
 #define TALKCAT_VST3 ""
 #define TALKCAT_RETIRED 1
#endif
#ifndef MOLTEN_VST3
 #define MOLTEN_VST3 ""
 #define MOLTEN_RETIRED 1
#endif
#ifndef GATECAT_VST3
 #define GATECAT_VST3 ""
 #define GATECAT_RETIRED 1
#endif
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include <set>

// The retired Cats are only tested when they are built (CAT_BUILD_RETIRED)
#ifndef HUMCAT_VST3
 #define CAT_NO_RETIRED 1
 #define HUMCAT_VST3 ""
 #define POLYBOARD_VST3 ""
 #define HALOCAT_VST3 ""
 #define HEROCAT_VST3 ""
 #define PINBALLCAT_VST3 ""
#endif

/** Cat Link's shared folder (as in Shared/Source/CatLink.cpp: on a Mac JUCE's temp folder is per program). */
juce::File catLinkFolder()
{
   #if JUCE_MAC
    return juce::File ("~/Library/Caches/CatSuite");
   #else
    return juce::File::getSpecialLocation (juce::File::tempDirectory);
   #endif
}


namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;
constexpr double samplesPerBeat = sampleRate * 60.0 / 120.0; // 24000

int failures = 0;

void check (bool condition, const juce::String& what)
{
    std::cout << (condition ? "  [ok]   " : "  [FAIL] ") << what << std::endl;
    if (! condition) ++failures;
}

struct TestPlayHead : public juce::AudioPlayHead
{
    bool playing = false;
    double ppq = 0.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (120.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setIsPlaying (playing);
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
        info.setTimeInSamples ((juce::int64) (ppq * samplesPerBeat));
        return info;
    }
};

std::unique_ptr<juce::AudioPluginInstance> loadPlugin (const juce::String& path)
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile (types, path);
    if (types.isEmpty())
    {
        std::cout << "Could not scan " << path << std::endl;
        return nullptr;
    }

    juce::String error;
    auto instance = format.createInstanceFromDescription (*types[0], sampleRate, blockSize, error);
    if (instance == nullptr)
        std::cout << "Could not instantiate " << path << ": " << error << std::endl;
    return instance;
}

struct Event
{
    int64_t time;
    juce::MidiMessage msg;
};

/** Runs one block through a plugin; returns its output with absolute timestamps. */
std::vector<Event> runBlock (juce::AudioPluginInstance& plugin, const std::vector<Event>& input, int64_t blockStart)
{
    juce::AudioBuffer<float> audio (juce::jmax (1, plugin.getTotalNumOutputChannels()), blockSize);
    audio.clear();
    juce::MidiBuffer midi;
    for (const auto& e : input)
        if (e.time >= blockStart && e.time < blockStart + blockSize)
            midi.addEvent (e.msg, (int) (e.time - blockStart));

    plugin.processBlock (audio, midi);

    std::vector<Event> out;
    for (const auto meta : midi)
        out.push_back ({ blockStart + meta.samplePosition, meta.getMessage() });
    return out;
}

/** Checks every note-on has a matching note-off (per channel / note). */
bool balanced (const std::vector<Event>& events, juce::String& report)
{
    std::map<std::pair<int, int>, int> count;
    for (const auto& e : events)
    {
        if (e.msg.isNoteOn())  ++count[{ e.msg.getChannel(), e.msg.getNoteNumber() }];
        if (e.msg.isNoteOff()) --count[{ e.msg.getChannel(), e.msg.getNoteNumber() }];
    }
    bool ok = true;
    for (const auto& [key, c] : count)
        if (c != 0)
        {
            ok = false;
            report << "ch" << key.first << "/" << key.second << "=" << c << " ";
        }
    return ok;
}

int countIf (const std::vector<Event>& events, const std::function<bool (const juce::MidiMessage&)>& pred)
{
    int n = 0;
    for (const auto& e : events) if (pred (e.msg)) ++n;
    return n;
}

void prepare (juce::AudioPluginInstance& p, TestPlayHead& ph)
{
    p.setPlayHead (&ph);
    p.enableAllBuses();
    p.prepareToPlay (sampleRate, blockSize);
}

//==============================================================================
void testChordCatStandalone (const juce::String& path)
{
    std::cout << "\nChord-Cat: one-finger triggering (transport stopped)" << std::endl;
    auto chord = loadPlugin (path);
    if (chord == nullptr) { ++failures; return; }

    std::cout << "  name: " << chord->getName() << ", MIDI out: " << (chord->producesMidi() ? "yes" : "no")
              << ", params: " << chord->getParameters().size() << std::endl;

    TestPlayHead ph;
    prepare (*chord, ph);

    std::vector<Event> in {
        { 100, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) },   // C3 -> pad 1 (Cmaj7)
        { 12000, juce::MidiMessage::noteOff (1, 60) },
        { 12100, juce::MidiMessage::noteOn (1, 40, (juce::uint8) 90) },  // outside trigger range -> pass through
        { 13000, juce::MidiMessage::noteOff (1, 40) },
        { 14000, juce::MidiMessage::controllerEvent (1, 1, 64) },        // CC passes through
        { 20000, juce::MidiMessage::noteOn (1, 61, (juce::uint8) 100) }, // C#3 -> pad 2 (Am7), voice-led
        { 30000, juce::MidiMessage::noteOff (1, 61) },
    };

    std::vector<Event> out;
    for (int64_t t = 0; t < 40000; t += blockSize)
        for (auto& e : runBlock (*chord, in, t)) out.push_back (e);

    std::vector<int> firstChord, secondChord;
    for (const auto& e : out)
    {
        if (e.msg.isNoteOn() && e.time == 100) firstChord.push_back (e.msg.getNoteNumber());
        if (e.msg.isNoteOn() && e.time == 20000) secondChord.push_back (e.msg.getNoteNumber());
    }

    juce::String notes1, notes2;
    for (int n : firstChord) notes1 << juce::MidiMessage::getMidiNoteName (n, true, true, 3) << " ";
    for (int n : secondChord) notes2 << juce::MidiMessage::getMidiNoteName (n, true, true, 3) << " ";
    std::cout << "  pad 1 -> " << notes1 << "| pad 2 -> " << notes2 << std::endl;

    std::set<int> pcs1;
    for (int n : firstChord) pcs1.insert (n % 12);
    check (firstChord.size() == 4 && pcs1 == std::set<int> { 0, 4, 7, 11 }, "C3 triggers Cmaj7 (4 voices) on the same sample");

    std::set<int> pcs2;
    for (int n : secondChord) pcs2.insert (n % 12);
    check (pcs2 == std::set<int> { 9, 0, 4, 7 }, "C#3 triggers Am7");

    int moved = 0;
    for (size_t i = 0; i < std::min (firstChord.size(), secondChord.size()); ++i)
        moved += std::abs (firstChord[i] - secondChord[i]);
    check (moved <= 8, "voice leading keeps Cmaj7 -> Am7 movement small (" + juce::String (moved) + " semitones total)");

    check (countIf (out, [] (const auto& m) { return m.isNoteOn() && m.getNoteNumber() == 40; }) == 1,
           "notes outside the trigger range pass through (key-switches / expression maps)");
    check (countIf (out, [] (const auto& m) { return m.isController() && m.getControllerNumber() == 1; }) == 1,
           "CC messages pass through");

    juce::String report;
    check (balanced (out, report), "all note-ons have note-offs " + report);

    // State round trip
    juce::MemoryBlock state;
    chord->getStateInformation (state);
    auto other = loadPlugin (path);
    other->setStateInformation (state.getData(), (int) state.getSize());
    juce::MemoryBlock state2;
    other->getStateInformation (state2);
    check (state == state2 && state.getSize() > 100, "state save / restore round-trip (" + juce::String ((int) state.getSize()) + " bytes)");

    chord->releaseResources();
}

//==============================================================================
void testChain (const juce::String& chordPath, const juce::String& pattPath, const juce::String& bendPath)
{
    std::cout << "\nChain: Chord-Cat -> Patt-Cat -> Bend-Cat (120 BPM, transport running)" << std::endl;
    auto chord = loadPlugin (chordPath);
    auto patt = loadPlugin (pattPath);
    auto bend = loadPlugin (bendPath);
    if (chord == nullptr || patt == nullptr || bend == nullptr) { ++failures; return; }

    TestPlayHead ph;
    ph.playing = true;
    prepare (*chord, ph);
    prepare (*patt, ph);
    prepare (*bend, ph);

    const int64_t bar = (int64_t) (4 * samplesPerBeat);
    std::vector<Event> in {
        { 0, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) },
        { 2 * bar - 2000, juce::MidiMessage::noteOff (1, 60) },
        { 2 * bar, juce::MidiMessage::noteOn (1, 63, (juce::uint8) 100) },
        { 4 * bar - 2000, juce::MidiMessage::noteOff (1, 63) },
    };

    std::vector<Event> chordOut, pattOut, bendOut;
    for (int64_t t = 0; t < 4 * bar + 24000; t += blockSize)
    {
        ph.ppq = (double) t / samplesPerBeat;
        auto a = runBlock (*chord, in, t);
        auto b = runBlock (*patt, a, t);
        auto c = runBlock (*bend, b, t);
        chordOut.insert (chordOut.end(), a.begin(), a.end());
        pattOut.insert (pattOut.end(), b.begin(), b.end());
        bendOut.insert (bendOut.end(), c.begin(), c.end());
    }

    // Patt-Cat default pattern: quarter-note chords
    std::set<int64_t> onTimes;
    bool onGrid = true;
    for (const auto& e : pattOut)
        if (e.msg.isNoteOn())
        {
            onTimes.insert (e.time);
            const double beats = (double) e.time / samplesPerBeat;
            if (std::abs (beats - std::round (beats)) * samplesPerBeat > 1.0) onGrid = false;
        }
    std::cout << "  Patt-Cat hits: " << onTimes.size() << ", note-ons: "
              << countIf (pattOut, [] (const auto& m) { return m.isNoteOn(); }) << std::endl;
    check (onTimes.size() == 16, "16 quarter-note hits over 4 bars (pattern 'Basic Quarters')");
    check (onGrid, "every hit lands exactly on the beat (sample-accurate, ppq-locked)");

    juce::String report;
    check (balanced (chordOut, report), "Chord-Cat output balanced " + report);
    report.clear();
    check (balanced (pattOut, report), "Patt-Cat output balanced " + report);

    // Bend-Cat: MPE
    std::set<int> noteChannels, bendChannels;
    bool bendBeforeNote = true;
    for (size_t i = 0; i < bendOut.size(); ++i)
    {
        const auto& m = bendOut[i].msg;
        if (m.isNoteOn())
        {
            noteChannels.insert (m.getChannel());
            bool found = false;
            for (size_t j = 0; j < i; ++j)
                if (bendOut[i].time - bendOut[j].time <= 1 && bendOut[j].msg.isPitchWheel() && bendOut[j].msg.getChannel() == m.getChannel())
                    found = true;
            bendBeforeNote = bendBeforeNote && found;
        }
        if (m.isPitchWheel()) bendChannels.insert (m.getChannel());
    }

    juce::String chans;
    for (int c : noteChannels) chans << c << " ";
    std::cout << "  Bend-Cat note channels: " << chans << "| pitch-bend messages: "
              << countIf (bendOut, [] (const auto& m) { return m.isPitchWheel(); }) << std::endl;

    check (! noteChannels.empty() && *noteChannels.begin() >= 2 && *noteChannels.rbegin() <= 16,
           "MPE: voices spread over member channels 2-16 (15 voices default)");
    check (noteChannels.size() >= 4, "chord voices get separate channels");
    check (bendBeforeNote, "each note-on is preceded by its channel's initial pitch-bend (same or previous sample)");

    bool hasMcm = false;
    for (size_t i = 0; i + 2 < bendOut.size(); ++i)
        if (bendOut[i].msg.isController() && bendOut[i].msg.getChannel() == 1 && bendOut[i].msg.getControllerNumber() == 100
            && bendOut[i].msg.getControllerValue() == 6 && bendOut[i + 1].msg.getControllerNumber() == 6)
            hasMcm = true;
    check (hasMcm, "MPE Configuration Message (RPN 6) sent on master channel 1");

    int minBend = 16383, maxBend = 0;
    for (const auto& e : bendOut)
        if (e.msg.isPitchWheel())
        {
            minBend = std::min (minBend, e.msg.getPitchWheelValue());
            maxBend = std::max (maxBend, e.msg.getPitchWheelValue());
        }
    std::cout << "  pitch-wheel range used: " << minBend << " .. " << maxBend << " (centre 8192)" << std::endl;
    check (maxBend > 8192 + 2000, "default 5-node envelope bends up (14-bit values above centre)");
    check (minBend == 8192, "no detune / drift by default: bends never go below centre");

    report.clear();
    check (balanced (bendOut, report), "Bend-Cat output balanced " + report);
}
//==============================================================================
// Regression tests for bugs found while testing in Cubase
//==============================================================================
void setParam (juce::AudioPluginInstance& p, const juce::String& name, const juce::String& valueText)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (100) == name)
        {
            prm->setValueNotifyingHost (prm->getValueForText (valueText));
            return;
        }
    std::cout << "  (parameter not found: " << name << ")" << std::endl;
    ++failures;
}

std::vector<Event> runAll (juce::AudioPluginInstance& p, TestPlayHead& ph, const std::vector<Event>& in, int64_t length)
{
    std::vector<Event> out;
    for (int64_t t = 0; t < length; t += blockSize)
    {
        ph.ppq = (double) t / samplesPerBeat;
        for (auto& e : runBlock (p, in, t)) out.push_back (e);
    }
    return out;
}

void testRegressions (const juce::String& chordPath, const juce::String& pattPath, const juce::String& bendPath)
{
    std::cout << "\nRegressions" << std::endl;
    using M = juce::MidiMessage;

    // --- Chord-Cat: several trigger keys held, then released -------------------------------
    {
        auto chord = loadPlugin (chordPath);
        TestPlayHead ph;
        prepare (*chord, ph);
        const std::vector<Event> in {
            { 1000, M::noteOn (1, 60, (juce::uint8) 100) }, { 1096, M::noteOn (1, 64, (juce::uint8) 100) },
            { 1192, M::noteOn (1, 67, (juce::uint8) 100) },
            { 30000, M::noteOff (1, 67) }, { 32400, M::noteOff (1, 64) }, { 34800, M::noteOff (1, 60) },
        };
        const auto out = runAll (*chord, ph, in, 48000);
        std::set<int64_t> onTimes;
        int onsetsAfterRelease = 0;
        for (const auto& e : out)
            if (e.msg.isNoteOn())
            {
                onTimes.insert (e.time);
                if (e.time >= 30000) ++onsetsAfterRelease;
            }
        check (onsetsAfterRelease == 0, "Chord-Cat: releasing held trigger keys fires no extra chords ("
                                        + juce::String (onsetsAfterRelease) + " note-ons after release)");
        check (onTimes.size() <= 2, "Chord-Cat: keys pressed together give one chord (a second onset only when the presses straddle a block)");
        juce::String report;
        check (balanced (out, report), "Chord-Cat: balanced after multi-key press " + report);
    }

    // --- Chord-Cat: strum can be long and shaped ------------------------------------------
    {
        auto chord = loadPlugin (chordPath);
        TestPlayHead ph;
        prepare (*chord, ph);
        setParam (*chord, "Strum", "300");
        setParam (*chord, "Strum Velocity Curve", "100");
        const std::vector<Event> in { { 0, M::noteOn (1, 60, (juce::uint8) 80) }, { 40000, M::noteOff (1, 60) } };
        const auto out = runAll (*chord, ph, in, 48000);
        std::vector<Event> ons;
        for (const auto& e : out) if (e.msg.isNoteOn()) ons.push_back (e);
        const double spreadMs = ons.size() > 1 ? (double) (ons.back().time - ons.front().time) / sampleRate * 1000.0 : 0.0;
        check (ons.size() == 4 && std::abs (spreadMs - 300.0) < 2.0,
               "Chord-Cat: 300 ms strum spreads the chord over 300 ms (" + juce::String (spreadMs, 1) + " ms)");
        check (ons.size() == 4 && ons.back().msg.getVelocity() > 2 * ons.front().msg.getVelocity(),
               "Chord-Cat: strum velocity curve is strong (" + juce::String (ons.empty() ? 0 : ons.front().msg.getVelocity()) + " -> "
               + juce::String (ons.empty() ? 0 : ons.back().msg.getVelocity()) + ")");

        // Shape +100 %: slow start, so the second note comes late (well after a third of the strum)
        auto chord2 = loadPlugin (chordPath);
        prepare (*chord2, ph);
        setParam (*chord2, "Strum", "300");
        setParam (*chord2, "Strum Shape", "100");
        const auto out2 = runAll (*chord2, ph, in, 48000);
        std::vector<int64_t> t2;
        for (const auto& e : out2) if (e.msg.isNoteOn()) t2.push_back (e.time);
        check (t2.size() == 4 && (double) (t2[1] - t2[0]) / sampleRate * 1000.0 < 30.0,
               "Chord-Cat: strum shape bunches notes (shaped timing)");
    }

    // --- Patt-Cat: chord changes a few ms after the beat (Cubase / late playing) ------------
    {
        auto chord = loadPlugin (chordPath);
        auto patt = loadPlugin (pattPath);
        TestPlayHead ph;
        ph.playing = true;
        prepare (*chord, ph);
        prepare (*patt, ph);
        const int64_t bar = (int64_t) (4 * samplesPerBeat);
        const int64_t late = 300; // ~6 ms
        const std::vector<Event> in {
            { late, M::noteOn (1, 60, (juce::uint8) 100) },
            { bar + late, M::noteOn (1, 61, (juce::uint8) 100) }, { bar + late + 200, M::noteOff (1, 60) },
            { 2 * bar + late, M::noteOn (1, 62, (juce::uint8) 100) }, { 2 * bar + late + 200, M::noteOff (1, 61) },
            { 3 * bar + late, M::noteOn (1, 63, (juce::uint8) 100) }, { 3 * bar + late + 200, M::noteOff (1, 62) },
            { 4 * bar - 1000, M::noteOff (1, 63) },
        };
        std::vector<Event> pattOut;
        for (int64_t t = 0; t < 4 * bar + 4800; t += blockSize)
        {
            ph.ppq = (double) t / samplesPerBeat;
            auto a = runBlock (*chord, in, t);
            for (auto& e : runBlock (*patt, a, t)) pattOut.push_back (e);
        }

        // Every quarter must sound for (nearly) its full gate: no beat lost, none cut to a blip
        int goodBeats = 0;
        for (int beat = 0; beat < 16; ++beat)
        {
            const int64_t start = (int64_t) (beat * samplesPerBeat);
            int64_t longest = 0;
            for (size_t i = 0; i < pattOut.size(); ++i)
            {
                const auto& on = pattOut[i];
                if (! on.msg.isNoteOn() || on.time < start || on.time > start + 2 * late) continue;
                for (size_t j = i + 1; j < pattOut.size(); ++j)
                    if (pattOut[j].msg.isNoteOff() && pattOut[j].msg.getNoteNumber() == on.msg.getNoteNumber()
                        && pattOut[j].msg.getChannel() == on.msg.getChannel())
                    { longest = std::max (longest, pattOut[j].time - on.time); break; }
            }
            if (longest > samplesPerBeat / 4) ++goodBeats;
        }
        check (goodBeats == 16, "Patt-Cat: chord changes just after the beat keep every hit ("
                                + juce::String (goodBeats) + "/16 beats sound)");
        juce::String report;
        check (balanced (pattOut, report), "Patt-Cat: balanced across late chord changes " + report);
    }

    // --- Patt-Cat: legato keyboard playing must not merge two chords, one velocity per chord --
    {
        auto patt = loadPlugin (pattPath);
        TestPlayHead ph;
        ph.playing = true;
        prepare (*patt, ph);
        const int64_t beat = (int64_t) samplesPerBeat;
        const std::vector<Event> in {
            { 10, M::noteOn (1, 60, (juce::uint8) 100) }, { 20, M::noteOn (1, 64, (juce::uint8) 100) },
            { 30, M::noteOn (1, 67, (juce::uint8) 60) },                                  // last key softer
            { 2 * beat - 4800, M::noteOn (1, 62, (juce::uint8) 100) }, { 2 * beat - 4790, M::noteOn (1, 65, (juce::uint8) 100) },
            { 2 * beat - 4780, M::noteOn (1, 69, (juce::uint8) 100) },
            { 2 * beat + 4800, M::noteOff (1, 60) }, { 2 * beat + 4800, M::noteOff (1, 64) }, { 2 * beat + 4800, M::noteOff (1, 67) },
            { 4 * beat - 100, M::noteOff (1, 62) }, { 4 * beat - 100, M::noteOff (1, 65) }, { 4 * beat - 100, M::noteOff (1, 69) },
        };
        const auto out = runAll (*patt, ph, in, 4 * beat + 4800);
        std::set<int> notesAtBeat2, velocitiesBeat0;
        for (const auto& e : out)
            if (e.msg.isNoteOn())
            {
                if (e.time >= 2 * beat && e.time < 2 * beat + 2400) notesAtBeat2.insert (e.msg.getNoteNumber());
                if (e.time < 2400) velocitiesBeat0.insert (e.msg.getVelocity());
            }
        check (notesAtBeat2 == std::set<int> { 62, 65, 69 }, "Patt-Cat: overlapping (legato) chords are not merged into one cluster ("
                                                            + juce::String ((int) notesAtBeat2.size()) + " notes)");
        check (velocitiesBeat0.size() == 1 && *velocitiesBeat0.begin() >= 90,
               "Patt-Cat: one velocity for the chord (loudest key), not the last key's");
    }

    // --- Bend-Cat: bend amount does not depend on the bend range; config before first note ---
    {
        auto bend = loadPlugin (bendPath);
        TestPlayHead ph;
        prepare (*bend, ph);
        setParam (*bend, "Bend Range", "24");
        std::vector<Event> in;
        for (int k = 0; k < 3; ++k)
            for (int n : { 48, 55, 64, 71 })
            {
                in.push_back ({ 48000 + k * 24000, M::noteOn (1, n + k, (juce::uint8) 100) });
                in.push_back ({ 48000 + k * 24000 + 23000, M::noteOff (1, n + k) });
            }
        const auto out = runAll (*bend, ph, in, 48000 * 3);

        int maxBend = 0;
        for (const auto& e : out) if (e.msg.isPitchWheel()) maxBend = std::max (maxBend, e.msg.getPitchWheelValue());
        const double maxSemis = (maxBend - 8192) / 8192.0 * 24.0;
        check (maxSemis > 1.5 && maxSemis < 2.1, "Bend-Cat: range 24 st still bends by the 2 st amount (max "
                                                 + juce::String (maxSemis, 2) + " st), not by half an octave or more");

        bool rangeBeforeFirstNote = false;
        for (size_t i = 0; i + 2 < out.size() && ! out[i].msg.isNoteOn(); ++i)
            if (out[i].time >= 47000 && out[i].msg.isController() && out[i].msg.getControllerNumber() == 100
                && out[i].msg.getControllerValue() == 0 && out[i + 1].msg.getControllerNumber() == 6
                && out[i + 1].msg.getControllerValue() == 24)
                rangeBeforeFirstNote = true;
        check (rangeBeforeFirstNote, "Bend-Cat: bend range (RPN 0 = 24) is re-sent right before the first note");
        juce::String report;
        check (balanced (out, report), "Bend-Cat: balanced " + report);
    }
}
//==============================================================================
void testPattCatBounce (const juce::String& path)
{
    std::cout << "\nPatt-Cat Bounce (120 BPM)" << std::endl;
    using M = juce::MidiMessage;
    const int64_t beat = (int64_t) samplesPerBeat;

    auto ons = [] (const std::vector<Event>& ev, int note)
    {
        std::vector<Event> r;
        for (const auto& e : ev) if (e.msg.isNoteOn() && e.msg.getNoteNumber() == note) r.push_back (e);
        return r;
    };

    // Keys, straight bounces: note + 4 bounces a quarter apart, getting quieter
    {
        auto patt = loadPlugin (path);
        TestPlayHead ph;
        ph.playing = true;
        prepare (*patt, ph);
        setParam (*patt, "Bounce", "Keys");
        setParam (*patt, "Bounce Notes", "4");
        setParam (*patt, "Bounce Curve", "0");
        setParam (*patt, "Bounce Fade Out", "60");
        setParam (*patt, "Mute A", "On");          // only the bounce, no pattern
        const auto out = runAll (*patt, ph, { { 0, M::noteOn (1, 72, (juce::uint8) 100) }, { 6 * beat, M::noteOff (1, 72) } }, 6 * beat);
        const auto hits = ons (out, 72);
        bool spacing = hits.size() == 5;
        for (size_t i = 1; spacing && i < hits.size(); ++i)
            spacing = std::abs ((hits[i].time - hits[i - 1].time) - beat) <= 1;
        bool fading = hits.size() == 5;
        for (size_t i = 1; fading && i < hits.size(); ++i)
            fading = hits[i].msg.getVelocity() < hits[i - 1].msg.getVelocity();
        check (spacing, "Keys mode: a key plus 4 bounces, a quarter note apart (" + juce::String ((int) hits.size()) + " hits)");
        check (fading, "Fade Out: every bounce is quieter than the one before");
        juce::String report;
        check (balanced (out, report), "Bounce output balanced " + report);
    }

    // Curve +: gaps shrink like a real ball;  While Held: letting go stops the bounces
    {
        auto patt = loadPlugin (path);
        TestPlayHead ph;
        ph.playing = true;
        prepare (*patt, ph);
        setParam (*patt, "Bounce", "Keys");
        setParam (*patt, "Bounce Notes", "6");
        setParam (*patt, "Bounce Curve", "60");
        setParam (*patt, "Mute A", "On");
        const auto out = runAll (*patt, ph, { { 0, M::noteOn (1, 60, (juce::uint8) 100) }, { 6 * beat, M::noteOff (1, 60) } }, 6 * beat);
        const auto hits = ons (out, 60);
        bool shrinking = hits.size() == 7;
        for (size_t i = 2; shrinking && i < hits.size(); ++i)
            shrinking = (hits[i].time - hits[i - 1].time) < (hits[i - 1].time - hits[i - 2].time);
        check (shrinking, "Curve +60: each gap is shorter than the last (bouncing ball)");

        auto held = loadPlugin (path);
        prepare (*held, ph);
        setParam (*held, "Bounce", "Keys");
        setParam (*held, "Bounce Notes", "8");
        setParam (*held, "Bounce Curve", "0");
        setParam (*held, "Bounce Play Mode", "While Held");
        setParam (*held, "Mute A", "On");
        const auto out2 = runAll (*held, ph, { { 0, M::noteOn (1, 64, (juce::uint8) 100) }, { beat + beat / 2, M::noteOff (1, 64) } }, 6 * beat);
        check (ons (out2, 64).size() == 2, "While Held: releasing the key stops the remaining bounces ("
                                           + juce::String ((int) ons (out2, 64).size()) + " hits)");
        juce::String report;
        check (balanced (out2, report), "While Held output balanced " + report);
    }

    // Pattern Notes: every pattern hit gets its bounces, an octave up
    {
        auto patt = loadPlugin (path);
        TestPlayHead ph;
        ph.playing = true;
        prepare (*patt, ph);
        setParam (*patt, "Bounce", "Pattern Notes");
        setParam (*patt, "Bounce Notes", "2");
        setParam (*patt, "Bounce Rate", "1/8");
        setParam (*patt, "Bounce Octave", "1");
        const auto out = runAll (*patt, ph, { { 0, M::noteOn (1, 60, (juce::uint8) 100) }, { 4 * beat, M::noteOff (1, 60) } }, 4 * beat + beat);
        check (ons (out, 72).size() >= 6, "Pattern Notes: pattern hits bounce (an octave up) - "
                                          + juce::String ((int) ons (out, 72).size()) + " bounces");
        juce::String report;
        check (balanced (out, report), "Pattern bounce output balanced " + report);
    }
}

//==============================================================================
void testDrumCat (const juce::String& path)
{
    std::cout << "\nDrum-Cat: pattern playback (120 BPM, transport running)" << std::endl;
    auto drum = loadPlugin (path);
    if (drum == nullptr) { ++failures; return; }
    TestPlayHead ph;
    ph.playing = true;
    prepare (*drum, ph);
    setParam (*drum, "Human", "0");

    const int64_t bar = (int64_t) (4 * samplesPerBeat);
    auto out = runAll (*drum, ph, {}, 4 * bar);
    {
        // Stop the transport and let the last note-offs come out
        ph.playing = false;
        for (int64_t t = 4 * bar; t < 4 * bar + 24000; t += blockSize)
            for (auto& e : runBlock (*drum, {}, t)) out.push_back (e);
        ph.playing = true;
    }

    int kicks = 0, snares = 0, ons = 0;
    std::set<int> notes;
    bool kickOnDownbeats = true;
    for (const auto& e : out)
        if (e.msg.isNoteOn())
        {
            ++ons;
            notes.insert (e.msg.getNoteNumber());
            if (e.msg.getNoteNumber() == 36) ++kicks;
            if (e.msg.getNoteNumber() == 38 || e.msg.getNoteNumber() == 37) ++snares;
        }
    for (int b = 0; b < 4; ++b)
    {
        bool found = false;
        for (const auto& e : out)
            if (e.msg.isNoteOn() && e.msg.getNoteNumber() == 36 && std::abs (e.time - b * bar) < (int64_t) (0.03 * samplesPerBeat))
                found = true;
        kickOnDownbeats = kickOnDownbeats && found;
    }
    std::cout << "  " << ons << " hits over 4 bars, " << kicks << " kicks, " << snares << " backbeats" << std::endl;
    check (ons > 30 && kicks >= 8 && snares >= 8, "Drum-Cat plays a full groove (kicks, backbeats, hats)");
    check (kickOnDownbeats, "kick lands on every downbeat (host-synced)");
    check (notes.count (42) > 0, "General MIDI map: closed hat on note 42");
    juce::String report;
    check (balanced (out, report), "Drum-Cat output balanced " + report);

    // Every style generates something sensible, and Sequential mapping moves the notes
    setParam (*drum, "MIDI Map", "Sequential C1");
    const auto seqOut = runAll (*drum, ph, {}, bar);
    bool inRange = true;
    for (const auto& e : seqOut) if (e.msg.isNoteOn()) inRange = inRange && e.msg.getNoteNumber() >= 36 && e.msg.getNoteNumber() <= 47;
    check (inRange, "Sequential C1 map keeps all lanes on pads C1-B1");

    // Key trigger with the transport stopped
    auto drum2 = loadPlugin (path);
    TestPlayHead stopped;
    prepare (*drum2, stopped);
    const std::vector<Event> keys { { 1000, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) }, { 1000 + bar, juce::MidiMessage::noteOff (1, 60) } };
    const auto keyOut = runAll (*drum2, stopped, keys, 2 * bar);
    int during = 0, after = 0;
    for (const auto& e : keyOut)
        if (e.msg.isNoteOn()) { if (e.time < 1000 + bar) ++during; else ++after; }
    check (during > 5 && after == 0, "holding a key plays the pattern while the transport is stopped, releasing stops it");
}

void testOrbitCat (const juce::String& path)
{
    std::cout << "\nOrbit-Cat: orbital arpeggiator (120 BPM)" << std::endl;
    auto orbit = loadPlugin (path);
    if (orbit == nullptr) { ++failures; return; }
    TestPlayHead ph;
    ph.playing = true;
    prepare (*orbit, ph);

    const int64_t bar = (int64_t) (4 * samplesPerBeat);
    std::vector<Event> in;
    for (int n : { 48, 60, 64, 67 })
    {
        in.push_back ({ 100, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
        in.push_back ({ 4 * bar, juce::MidiMessage::noteOff (1, n) });
    }
    const auto out = runAll (*orbit, ph, in, 4 * bar + 48000);

    std::map<int, int> perNote;
    bool onGrid = true;
    int64_t lastOn = 0;
    for (const auto& e : out)
        if (e.msg.isNoteOn())
        {
            ++perNote[e.msg.getNoteNumber()];
            const double sixteenths = (double) e.time / (samplesPerBeat / 4.0);
            if (std::abs (sixteenths - std::round (sixteenths)) * (samplesPerBeat / 4.0) > 1.0) onGrid = false;
            lastOn = e.time;
        }
    juce::String counts;
    for (auto& [n, c] : perNote) counts << juce::MidiMessage::getMidiNoteName (n, true, true, 3) << "=" << c << " ";
    std::cout << "  triggers per note: " << counts << std::endl;
    check (perNote.size() == 4, "every held note orbits and plays");
    check (perNote[48] > 0 && perNote[67] > 0 && perNote.begin()->second != perNote.rbegin()->second,
           "inner and outer orbits play at different rates (Kepler)");
    check (onGrid, "Quantize 1/16 puts every trigger on the 16th grid");
    check (lastOn <= 4 * bar + (int64_t) (samplesPerBeat / 4.0), "releasing the keys stops the orbits");
    juce::String report;
    check (balanced (out, report), "Orbit-Cat output balanced " + report);
}
//==============================================================================
// Sing-Cat: makes audio, so these tests look at the sound itself
//==============================================================================
struct Rendered { std::vector<float> mono; float peak = 0.0f; bool finite = true; double cpu = 0.0; int midiOut = 0; };

Rendered renderAudio (juce::AudioPluginInstance& p, const std::vector<Event>& in, int64_t length)
{
    Rendered r;
    juce::AudioBuffer<float> audio (juce::jmax (1, p.getTotalNumOutputChannels()), blockSize);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int64_t t = 0; t < length; t += blockSize)
    {
        audio.clear();
        juce::MidiBuffer midi;
        for (const auto& e : in)
            if (e.time >= t && e.time < t + blockSize)
                midi.addEvent (e.msg, (int) (e.time - t));
        p.processBlock (audio, midi);
        r.midiOut += midi.getNumEvents();
        for (int i = 0; i < blockSize; ++i)
        {
            float m = 0.0f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
            {
                const float v = audio.getSample (c, i);
                r.finite = r.finite && std::isfinite (v);
                r.peak = juce::jmax (r.peak, std::abs (v));
                m += v;
            }
            r.mono.push_back (m / (float) audio.getNumChannels());
        }
    }
    r.cpu = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0 / ((double) length / sampleRate);
    return r;
}

float rms (const std::vector<float>& x, int64_t from, int64_t to)
{
    double sum = 0.0;
    from = juce::jlimit<int64_t> (0, (int64_t) x.size(), from);
    to = juce::jlimit<int64_t> (from, (int64_t) x.size(), to);
    for (auto i = from; i < to; ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
    return to > from ? (float) std::sqrt (sum / (double) (to - from)) : 0.0f;
}

/** Fundamental by normalised autocorrelation (60..1000 Hz) with parabolic refinement. */
double pitchOf (const std::vector<float>& x, int64_t from, int length)
{
    const int minLag = (int) (sampleRate / 1000.0), maxLag = (int) (sampleRate / 60.0);
    std::vector<double> ac ((size_t) maxLag + 2, 0.0);
    for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
    {
        double s = 0.0, e1 = 0.0, e2 = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double a = x[(size_t) (from + i)], b = x[(size_t) (from + i + lag)];
            s += a * b; e1 += a * a; e2 += b * b;
        }
        ac[(size_t) lag] = s / std::sqrt (e1 * e2 + 1.0e-20);
    }
    int best = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
        if (ac[(size_t) lag] > ac[(size_t) best] * 1.0 + 0.0 && ac[(size_t) lag] > 0.0) best = lag;
    // prefer the first strong peak (avoid octave errors)
    for (int lag = minLag; lag <= maxLag; ++lag)
        if (ac[(size_t) lag] > 0.85 * ac[(size_t) best] && ac[(size_t) lag] >= ac[(size_t) lag - 1] && ac[(size_t) lag] >= ac[(size_t) lag + 1])
        { best = lag; break; }
    const double y0 = ac[(size_t) best - 1], y1 = ac[(size_t) best], y2 = ac[(size_t) best + 1];
    const double shift = 0.5 * (y0 - y2) / (y0 - 2.0 * y1 + y2 + 1.0e-12);
    return sampleRate / ((double) best + shift);
}

/** Energy of the signal in a frequency band (Goertzel over the harmonics' range). */
double bandEnergy (const std::vector<float>& x, int64_t from, int length, double lo, double hi)
{
    double total = 0.0;
    for (double f = lo; f <= hi; f += 10.0)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sampleRate, c = 2.0 * std::cos (w);
        double s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / length);
            const double s0 = x[(size_t) (from + i)] * win + c * s1 - s2;
            s2 = s1; s1 = s0;
        }
        total += s1 * s1 + s2 * s2 - c * s1 * s2;
    }
    return total;
}

void testSingCat (const juce::String& path)
{
    std::cout << "\nSing-Cat: physically modelled cat & human voices" << std::endl;
    auto talk = loadPlugin (path);
    if (talk == nullptr) { ++failures; return; }
    TestPlayHead ph;
    prepare (*talk, ph);
    check (talk->getTotalNumOutputChannels() == 2, "stereo instrument output");

    // A steady soloist: tenor, no vibrato / drift / room, so the pitch is easy to measure
    setParam (*talk, "Mode", "Solo");
    setParam (*talk, "Cast", "Men");
    setParam (*talk, "Style", "Chant");
    setParam (*talk, "Drift", "0");
    setParam (*talk, "Vibrato", "0");
    setParam (*talk, "Breath", "0");
    setParam (*talk, "Room Mix", "0");
    setParam (*talk, "Release", "300");
    const int64_t sec = (int64_t) sampleRate;
    const std::vector<Event> note { { 0, juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100) }, { 2 * sec, juce::MidiMessage::noteOff (1, 57) } };
    const auto r = renderAudio (*talk, note, 4 * sec);
    const double f0 = pitchOf (r.mono, sec / 2, 9600);
    std::cout << "  A3: " << juce::String (f0, 2) << " Hz (expected 220), level " << juce::String (rms (r.mono, sec / 2, sec), 3)
              << ", tail " << juce::String (rms (r.mono, (int64_t) (3.5 * (double) sec), 4 * sec), 6) << std::endl;
    check (r.finite, "no NaN / Inf in the output");
    check (rms (r.mono, sec / 2, sec) > 0.02f, "the singer is clearly audible");
    check (std::abs (1200.0 * std::log2 (f0 / 220.0)) < 15.0, "sings A3 in tune (within 15 cents incl. the singer's own detune)");
    check (rms (r.mono, (int64_t) (3.5 * (double) sec), 4 * sec) < 1.0e-3f, "falls silent after the release");
    check (r.midiOut == 0, "no MIDI output (it is an instrument)");

    // Vowels: /i/ has its first formant low, /a/ high
    auto vowel = [&] (const char* x, const char* y)
    {
        setParam (*talk, "Vowel Front-Back", x);
        setParam (*talk, "Vowel Close-Open", y);
        const auto v = renderAudio (*talk, { { 0, juce::MidiMessage::noteOn (1, 45, (juce::uint8) 100) }, { sec, juce::MidiMessage::noteOff (1, 45) } }, 2 * sec);
        return bandEnergy (v.mono, sec / 2, 8192, 200, 400) / bandEnergy (v.mono, sec / 2, 8192, 600, 900);
    };
    const double ratioI = vowel ("0.06", "0.06"), ratioA = vowel ("0.55", "0.95");
    std::cout << "  low/mid formant energy: /i/ " << juce::String (ratioI, 2) << ", /a/ " << juce::String (ratioA, 3) << std::endl;
    check (ratioI > 4.0 * ratioA, "vowel chart moves the formants (/i/ low F1, /a/ high F1)");

    // MPE: per-note bend with a 48 semitone range
    setParam (*talk, "Mode", "Choir");
    setParam (*talk, "MPE", "On");
    setParam (*talk, "Bend Range", "48");
    const int up12 = 8192 + (int) std::lround (8191.0 * 12.0 / 48.0);
    const auto mpe = renderAudio (*talk, { { 0, juce::MidiMessage::noteOn (2, 57, (juce::uint8) 100) },
                                           { 10, juce::MidiMessage::pitchWheel (2, up12) },
                                           { sec, juce::MidiMessage::noteOff (2, 57) } }, 2 * sec);
    const double bent = pitchOf (mpe.mono, sec / 2, 9600);
    std::cout << "  MPE bend +12: " << juce::String (bent, 1) << " Hz" << std::endl;
    check (std::abs (1200.0 * std::log2 (bent / 440.0)) < 25.0, "MPE pitch bend (range 48) moves the note an octave up");

    // Regression (found in Cubase): letting go of a chord must only fade - no jump in level -
    // and no singer takes an audible breath afterwards, even with Breath at 100 %
    {
        auto choir = loadPlugin (path);
        prepare (*choir, ph);
        setParam (*choir, "Mode", "Tutti");
        setParam (*choir, "Singers", "16");
        setParam (*choir, "Breath", "100");
        setParam (*choir, "Room Mix", "0");
        setParam (*choir, "Release", "400");
        std::vector<Event> held;
        for (int n : { 48, 55, 60, 64 })
        {
            held.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
            held.push_back ({ sec, juce::MidiMessage::noteOff (1, n) });
        }
        const auto rel = renderAudio (*choir, held, 3 * sec);
        const float before = rms (rel.mono, sec - 4800, sec);
        float loudestAfter = 0.0f;
        for (int64_t t = sec; t < 2 * sec; t += 960)
            loudestAfter = juce::jmax (loudestAfter, rms (rel.mono, t, t + 960));
        const float tail = rms (rel.mono, (int64_t) (2.2 * (double) sec), 3 * sec);
        std::cout << "  chord release: before " << juce::String (before, 4) << ", loudest 20 ms after " << juce::String (loudestAfter, 4)
                  << ", tail " << juce::String (tail, 6) << std::endl;
        check (loudestAfter < before * 1.15f, "releasing a chord only fades (no level jump)");
        check (tail < 1.0e-3f, "no breathing noise after the phrase, even with Breath 100 %");
    }

    // Every preset sings, stays finite and below clipping
    bool allOk = true;
    juce::String quiet;
    for (int i = 0; i < talk->getNumPrograms(); ++i)
    {
        auto fresh = loadPlugin (path);
        prepare (*fresh, ph);
        fresh->setCurrentProgram (i);
        std::vector<Event> chord;
        for (int n : { 48, 55, 60, 64 })
        {
            chord.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
            chord.push_back ({ (int64_t) (1.5 * (double) sec), juce::MidiMessage::noteOff (1, n) });
        }
        const auto pr = renderAudio (*fresh, chord, 2 * sec);
        const float level = rms (pr.mono, sec / 2, (int64_t) (1.4 * (double) sec));
        if (! pr.finite || pr.peak > 1.0f || level < 0.005f)
        {
            allOk = false;
            quiet << fresh->getProgramName (i) << " (rms " << juce::String (level, 4) << ", peak " << juce::String (pr.peak, 2) << ") ";
        }
    }
    check (allOk && talk->getNumPrograms() >= 16, juce::String (talk->getNumPrograms()) + " presets all sing, finite and unclipped " + quiet);

    // Regression: releasing a chord (fingers lifting a few ms apart) must never get louder
    {
        auto choir = loadPlugin (path);
        prepare (*choir, ph);
        setParam (*choir, "Mode", "Tutti");
        setParam (*choir, "Singers", "16");
        setParam (*choir, "Breath", "60");
        setParam (*choir, "Release", "900");
        std::vector<Event> ev;
        int k = 0;
        for (int n : { 48, 55, 60, 64 })
        {
            ev.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
            ev.push_back ({ 3 * sec + 1200 * k++, juce::MidiMessage::noteOff (1, n) });
        }
        const auto rr = renderAudio (*choir, ev, 4 * sec);
        auto shortRms = [&rr] (int64_t from, int64_t to)
        {
            float mx = 0.0f;
            for (auto t = from; t + 480 < to; t += 120) mx = juce::jmax (mx, rms (rr.mono, t, t + 480));
            return mx;
        };
        const float held = shortRms (2 * sec, 3 * sec), released = shortRms (3 * sec, 3 * sec + sec / 2);
        std::cout << "  chord release: held max " << juce::String (held, 3) << ", after release max " << juce::String (released, 3) << std::endl;
        check (released <= held * 1.05f, "no level stab when a Tutti chord is released note by note");
    }

    // Words: each note sings the next syllable; "sh" of "shoo" is a real fricative (hiss)
    {
        auto words = loadPlugin (path);
        prepare (*words, ph);
        int doowop = -1;
        for (int i = 0; i < words->getNumPrograms(); ++i)
            if (words->getProgramName (i) == "Doo-Wop Words") doowop = i;
        words->setCurrentProgram (juce::jmax (0, doowop));
        setParam (*words, "Room Mix", "0");
        std::vector<Event> ev;
        for (int k = 0; k < 6; ++k)
        {
            ev.push_back ({ (int64_t) k * sec / 2, juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100) });
            ev.push_back ({ (int64_t) k * sec / 2 + sec * 2 / 5, juce::MidiMessage::noteOff (1, 52) });
        }
        const auto wr = renderAudio (*words, ev, 3 * sec);
        // syllables: doo bee doo wah shoo bop -> note 4 = "wah", note 5 = "shoo"
        const double wah = bandEnergy (wr.mono, 3 * sec / 2 + 600, 2400, 3000, 7000) / (bandEnergy (wr.mono, 3 * sec / 2 + 600, 2400, 150, 1500) + 1.0e-12);
        const double shoo = bandEnergy (wr.mono, 2 * sec + 600, 2400, 3000, 7000) / (bandEnergy (wr.mono, 2 * sec + 600, 2400, 150, 1500) + 1.0e-12);
        std::cout << "  words: high/low energy at the start of 'wah' " << juce::String (wah, 4) << ", of 'shoo' " << juce::String (shoo, 4) << std::endl;
        check (doowop >= 0 && wr.finite && shoo > 3.0 * wah, "lyrics: each note sings the next syllable and 'sh' is a hissing fricative");
    }

    // 64 singers in Tutti: CPU
    auto big = loadPlugin (path);
    prepare (*big, ph);
    setParam (*big, "Mode", "Tutti");
    setParam (*big, "Singers", "64");
    std::vector<Event> chord;
    for (int n : { 48, 55, 60, 64 })
        chord.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
    const auto tutti = renderAudio (*big, chord, 2 * sec);
    std::cout << "  64-singer Tutti: " << juce::String (tutti.cpu * 100.0, 1) << "% of one core, peak " << juce::String (tutti.peak, 2) << std::endl;
    check (tutti.finite && tutti.cpu < 0.8, "64 singers run in real time");

    juce::MemoryBlock state, state2;
    talk->getStateInformation (state);
    auto other = loadPlugin (path);
    other->setStateInformation (state.getData(), (int) state.getSize());
    other->getStateInformation (state2);
    check (state == state2 && state.getSize() > 100, "state save / restore round-trip incl. stage + path (" + juce::String ((int) state.getSize()) + " bytes)");
}
void testPresetPrograms()
{
    std::cout << "\nFactory presets exposed to the host" << std::endl;
    struct P { const char* path; const char* name; int minCount; };
    for (const auto& pl : { P { BENDCAT_VST3, "Bend-Cat", 25 }, P { DRUMCAT_VST3, "Drum-Cat", 24 }, P { ORBITCAT_VST3, "Orbit-Cat", 32 }, P { SINGCAT_VST3, "Sing-Cat", 48 }, P { BASSCAT_VST3, "Bass-Cat", 24 }, P { GLIDECAT_VST3, "Glide-Cat", 40 }, P { LIFECAT_VST3, "Life-Cat", 27 } })
    {
        auto plug = loadPlugin (pl.path);
        if (plug == nullptr) { ++failures; continue; }
        TestPlayHead ph;
        prepare (*plug, ph);
        bool allNamed = true, statesDiffer = false;
        juce::MemoryBlock first;
        for (int i = 0; i < plug->getNumPrograms(); ++i)
        {
            plug->setCurrentProgram (i);
            allNamed = allNamed && plug->getProgramName (i).isNotEmpty();
            juce::MemoryBlock st;
            plug->getStateInformation (st);
            if (i == 0) first = st; else statesDiffer = statesDiffer || ! (st == first);
        }
        check (plug->getNumPrograms() >= pl.minCount && allNamed && statesDiffer,
               juce::String (pl.name) + ": " + juce::String (plug->getNumPrograms()) + " named presets that change the sound");
    }
}
juce::String paramText (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (100) == name)
            return prm->getCurrentValueAsText();
    return "(missing)";
}

void testCatLink()
{
    std::cout << "\nCat Link: shared groove and chain presets between the Cats" << std::endl;
    auto drum = loadPlugin (DRUMCAT_VST3);
    auto patt = loadPlugin (PATTCAT_VST3);
    auto orbit = loadPlugin (ORBITCAT_VST3);
    auto chord = loadPlugin (CHORDCAT_VST3);
    auto bend = loadPlugin (BENDCAT_VST3);
    auto bassc = loadPlugin (BASSCAT_VST3);
    if (! drum || ! patt || ! orbit || ! chord || ! bend || ! bassc) { ++failures; return; }
    setParam (*bassc, "Follow Drum Groove", "1");

    setParam (*patt, "Follow Drum Groove", "1");
    setParam (*orbit, "Follow Drum Groove", "1");
    setParam (*chord, "Follow Drum Groove", "1");
    setParam (*drum, "Human", "6");
    setParam (*drum, "Swing", "30");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);

    std::cout << "  Drum swing 30 % / human 6 ms -> Patt " << paramText (*patt, "Global Swing") << ", Orbit " << paramText (*orbit, "Swing")
              << ", Chord swing " << paramText (*chord, "Swing") << " / " << paramText (*chord, "Humanize Timing") << std::endl;
    check (paramText (*patt, "Global Swing").getIntValue() == 30, "Patt-Cat follows Drum-Cat's swing");
    check (std::abs (paramText (*bassc, "Swing").getFloatValue() - 30.0f) < 0.6f, "Bass-Cat follows Drum-Cat's swing");
    check (std::abs (paramText (*orbit, "Swing").getFloatValue() - 30.0f) < 0.6f, "Orbit-Cat follows Drum-Cat's swing");
    check (paramText (*chord, "Swing").getIntValue() == 58 && std::abs (paramText (*chord, "Humanize Timing").getFloatValue() - 6.0f) < 0.2f,
           "Chord-Cat follows Drum-Cat's swing (as 58 % MPC swing) and timing");

    // A chain picked in "another Cat": written straight into the link file
    {
        juce::XmlElement x ("CATLINK");
        if (auto old = juce::XmlDocument::parse (catLinkFolder().getChildFile ("CatSuiteLink.xml")))
            x = *old;
        auto* c = x.getChildByName ("CHAIN");
        if (c == nullptr) c = x.createNewChildElement ("CHAIN");
        c->setAttribute ("name", "Trap Night");
        c->setAttribute ("stamp", juce::String (juce::Time::currentTimeMillis() + 10));
        c->setAttribute ("source", "host-test");
        x.writeTo (catLinkFolder().getChildFile ("CatSuiteLink.xml"));
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1200);
    auto now = [] (juce::AudioPluginInstance& p) { return p.getProgramName (p.getCurrentProgram()); };
    std::cout << "  chain 'Trap Night' -> " << now (*chord) << " / " << now (*patt) << " / " << now (*bend) << " / " << now (*drum) << std::endl;
    std::cout << "  Drum style " << paramText (*drum, "Style") << ", Chord scale " << paramText (*chord, "Scale") << ", Bend amount "
              << paramText (*bend, "Bend Amount") << std::endl;
    check (paramText (*drum, "Style") == "Trap" && paramText (*chord, "Scale").containsIgnoreCase ("Minor") && paramText (*bend, "Bend Amount").getIntValue() == 5
               && paramText (*bassc, "Style") == "808",
           "a chain preset picked in one Cat loads the matching preset in every Cat");
}
void testBassCat()
{
    std::cout << "\nBass-Cat: bass lines that follow the chords (120 BPM)" << std::endl;
    auto bass = loadPlugin (BASSCAT_VST3);
    if (bass == nullptr) { ++failures; return; }
    TestPlayHead ph;
    ph.playing = true;
    prepare (*bass, ph);

    const int64_t bar = (int64_t) (4 * samplesPerBeat);
    std::vector<Event> in;
    for (int n : { 48, 51, 55, 58 })   // C minor 7 for two bars ...
    {
        in.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
        in.push_back ({ 2 * bar - 200, juce::MidiMessage::noteOff (1, n) });
    }
    for (int n : { 53, 57, 60 })       // ... then F major for two bars
    {
        in.push_back ({ 2 * bar - 100, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
        in.push_back ({ 4 * bar - 200, juce::MidiMessage::noteOff (1, n) });
    }
    const auto out = runAll (*bass, ph, in, 4 * bar + 24000);

    int ons = 0, onDownbeat = -1, onBar3 = -1, low = 128, high = 0, maxOverlap = 0, sounding = 0;
    std::set<int> pcsFirst, pcsSecond;
    for (const auto& e : out)
    {
        if (e.msg.isNoteOn())
        {
            ++ons;
            const int n = e.msg.getNoteNumber();
            low = juce::jmin (low, n); high = juce::jmax (high, n);
            if (e.time < 200 && onDownbeat < 0) onDownbeat = n;
            if (std::abs (e.time - 2 * bar) < 400 && onBar3 < 0) onBar3 = n;
            (e.time < 2 * bar - 400 ? pcsFirst : pcsSecond).insert (n % 12);
            maxOverlap = juce::jmax (maxOverlap, ++sounding);
        }
        else if (e.msg.isNoteOff()) sounding = juce::jmax (0, sounding - 1);
    }
    std::cout << "  " << ons << " notes, range " << juce::MidiMessage::getMidiNoteName (low, true, true, 3) << " - "
              << juce::MidiMessage::getMidiNoteName (high, true, true, 3) << ", downbeat " << onDownbeat << ", bar 3 " << onBar3 << std::endl;
    check (ons >= 8, "plays a bass line while a chord is held");
    check (onDownbeat >= 0 && onDownbeat % 12 == 0 && onDownbeat < 48, "C minor 7 -> the line starts on a low C on the downbeat");
    check (onBar3 >= 0 && onBar3 % 12 == 5, "after the change to F major the next downbeat plays F");
    check (low >= 16 && high <= 64, "stays in the bass register");
    check (maxOverlap <= 2, "monophonic (only slides overlap)");
    juce::String report;
    check (balanced (out, report), "Bass-Cat output balanced " + report);

    // Inversion: E G C (C major, 1st inversion) still has C as the root
    auto inv = loadPlugin (BASSCAT_VST3);
    prepare (*inv, ph);
    std::vector<Event> in2;
    for (int n : { 52, 55, 60 })
    {
        in2.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) });
        in2.push_back ({ bar, juce::MidiMessage::noteOff (1, n) });
    }
    const auto out2 = runAll (*inv, ph, in2, bar + 24000);
    int first = -1;
    for (const auto& e : out2) if (e.msg.isNoteOn()) { first = e.msg.getNoteNumber(); break; }
    check (first >= 0 && first % 12 == 0, "chord analysis finds the root of an inversion (E-G-C -> C)");

    // Nothing held, no latch: silence
    auto quiet = loadPlugin (BASSCAT_VST3);
    prepare (*quiet, ph);
    const auto out3 = runAll (*quiet, ph, {}, bar);
    check (countIf (out3, [] (const juce::MidiMessage& m) { return m.isNoteOn(); }) == 0, "silent when no chord is held");
}
void testChordCatStrum()
{
    std::cout << "\nChord-Cat Strum engine" << std::endl;
    TestPlayHead stopped;
    auto strumRun = [&] (std::function<void (juce::AudioPluginInstance&)> setup, int64_t length, bool playing = false)
    {
        auto c = loadPlugin (CHORDCAT_VST3);
        TestPlayHead ph;
        ph.playing = playing;
        prepare (*c, ph);
        setup (*c);
        std::vector<Event> in { { 0, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) }, { length - 4800, juce::MidiMessage::noteOff (1, 60) } };
        return runAll (*c, ph, in, length);
    };
    auto onsOf = [] (const std::vector<Event>& out) { std::vector<Event> v; for (auto& e : out) if (e.msg.isNoteOn()) v.push_back (e); return v; };

    // Down strum, 100 ms: highest note first, last note ~100 ms later
    auto down = onsOf (strumRun ([] (auto& c) { setParam (c, "Strum", "100"); setParam (c, "Strum Direction", "Down"); }, 48000));
    const double spanMs = down.size() > 1 ? (double) (down.back().time - down.front().time) / sampleRate * 1000.0 : 0.0;
    bool descending = down.size() > 2;
    for (size_t i = 1; i < down.size(); ++i) descending = descending && down[i].msg.getNoteNumber() < down[i - 1].msg.getNoteNumber();
    std::cout << "  down strum: " << down.size() << " notes over " << juce::String (spanMs, 1) << " ms" << std::endl;
    check (descending && std::abs (spanMs - 100.0) < 3.0, "Down strum: high to low, spread over the strum time");

    // Octave stack: the chord again an octave higher
    auto stacked = onsOf (strumRun ([] (auto& c) { setParam (c, "Strum", "60"); setParam (c, "Strum Octave Stack", "1"); }, 48000));
    check (stacked.size() == 2 * down.size(), "octave stack doubles the chord one octave up (" + juce::String ((int) stacked.size()) + " notes)");

    // Round trip with 2 strokes: up then back down, the turning note not struck twice
    auto trip = onsOf (strumRun ([] (auto& c) { setParam (c, "Strum", "80"); setParam (c, "Strum Repeats", "2"); setParam (c, "Strum Round Trip", "1"); }, 48000));
    check (trip.size() == 2 * down.size() - 1 && trip[down.size()].msg.getNoteNumber() < trip[down.size() - 1].msg.getNoteNumber(),
           "Round Trip: up, then back down (" + juce::String ((int) trip.size()) + " notes)");

    // Burst 1/8 with the transport running: one stroke per eighth note while held (1 bar = 8 strokes)
    auto burst = strumRun ([] (auto& c) { setParam (c, "Strum", "20"); setParam (c, "Strum Burst", "1/8"); setParam (c, "Strum Direction", "Guitar"); },
                           (int64_t) (4 * samplesPerBeat) + 4800, true);
    std::set<int64_t> strokes;
    for (auto& e : onsOf (burst)) strokes.insert ((int64_t) std::llround ((double) e.time / (samplesPerBeat / 2.0)));
    juce::String report;
    check (strokes.size() >= 8 && balanced (burst, report), "Burst 1/8: re-strums the held chord on every eighth, balanced " + report);
}
} // namespace

void testGlideCat()
{
    std::cout << "\nGlide-Cat: voice-leading poly glide synth" << std::endl;
    auto glide = loadPlugin (GLIDECAT_VST3);
    if (glide == nullptr) { ++failures; return; }
    TestPlayHead ph;
    prepare (*glide, ph);
    check (glide->getTotalNumOutputChannels() == 2, "stereo instrument output");

    // A plain sine voice with no expression / effects, so the pitch is easy to measure
    for (auto [n, v] : { std::pair { "Layer II On", "0" }, { "Layer I Saw", "0" }, { "Layer I Pulse", "0" }, { "Layer I Sine", "1" },
                         { "Layer I Noise", "0" }, { "Layer I Unison", "1" }, { "Layer I Detune", "0" }, { "Layer I Fine", "0" },
                         { "Layer I LP Cutoff", "18000" }, { "Layer I Filter EG Depth", "0" }, { "Layer I Attack", "0.005" },
                         { "Layer I Release", "0.2" }, { "Swell", "0" }, { "Brighten", "0" }, { "Drift", "0" }, { "Timbre Wander", "0" },
                         { "Vibrato Depth", "0" }, { "Ensemble Mix", "0" }, { "Prism Mix", "0" }, { "Room Mix", "0" },
                         { "Glide Mode", "Time" }, { "Glide Time", "300" }, { "Glide Curve", "Linear" }, { "Glide Spread", "0" },
                         { "Glide Path", "Direct" }, { "Stagger", "0" }, { "Release Bend", "0" }, { "Autopilot", "Off" } })
        setParam (*glide, n, v);

    const int64_t sec = (int64_t) sampleRate;
    // A3 for 1 s, then A4: the voice glides up an octave over 300 ms instead of restarting
    const auto r = renderAudio (*glide, { { 0, juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100) },
                                          { sec, juce::MidiMessage::noteOff (1, 57) },
                                          { sec, juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100) },
                                          { 2 * sec, juce::MidiMessage::noteOff (1, 69) } }, 3 * sec);
    const double fA = pitchOf (r.mono, sec / 2, 4800), fMid = pitchOf (r.mono, sec + sec * 13 / 100, 1600), fB = pitchOf (r.mono, sec * 17 / 10, 4800);
    std::cout << "  A3 " << juce::String (fA, 1) << " Hz -> mid-glide " << juce::String (fMid, 1) << " Hz -> A4 " << juce::String (fB, 1)
              << " Hz, level " << juce::String (rms (r.mono, sec / 2, sec), 3) << std::endl;
    check (r.finite, "no NaN / Inf in the output");
    check (rms (r.mono, sec / 2, sec) > 0.02f, "the voice is clearly audible");
    check (std::abs (1200.0 * std::log2 (fA / 220.0)) < 10.0, "plays A3 in tune");
    check (std::abs (1200.0 * std::log2 (fB / 440.0)) < 10.0, "arrives at A4 in tune");
    check (fMid > 250.0 && fMid < 400.0, "is in between half-way through the glide (it glides, it does not jump)");
    check (rms (r.mono, sec + sec / 10, sec + sec / 5) > 0.5f * rms (r.mono, sec / 2, sec), "no gap while gliding to the next note");
    check (rms (r.mono, (int64_t) (2.8 * (double) sec), 3 * sec) < 1.0e-3f, "falls silent after the release");
    check (r.midiOut == 0, "no MIDI output (it is an instrument)");

    // Chord to chord: C-E-G-B -> F-A-C-E, all voices glide, no clicks, stays below clipping
    setParam (*glide, "Layer II On", "1");
    setParam (*glide, "Layer I Saw", "0.8");
    setParam (*glide, "Layer I Unison", "3");
    setParam (*glide, "Room Mix", "0.3");
    std::vector<Event> chords;
    for (int n : { 48, 60, 64, 67, 71 }) chords.push_back ({ 0, juce::MidiMessage::noteOn (1, n, (juce::uint8) 110) });
    for (int n : { 48, 60, 64, 67, 71 }) chords.push_back ({ sec, juce::MidiMessage::noteOff (1, n) });
    for (int n : { 53, 65, 69, 72, 76 }) chords.push_back ({ sec + 64, juce::MidiMessage::noteOn (1, n, (juce::uint8) 110) });
    for (int n : { 53, 65, 69, 72, 76 }) chords.push_back ({ 2 * sec, juce::MidiMessage::noteOff (1, n) });
    const auto c = renderAudio (*glide, chords, 3 * sec);
    auto maxStepIn = [&] (int64_t from, int64_t to)
    {
        float m = 0.0f;
        for (auto i = (size_t) from; i < (size_t) to; ++i) m = juce::jmax (m, std::abs (c.mono[i + 1] - c.mono[i]));
        return m;
    };
    const float steady = maxStepIn (sec / 2, sec - 2000), maxStep = maxStepIn (sec - 2000, sec + sec / 2);
    std::cout << "  chord change: peak " << juce::String (c.peak, 2) << ", largest sample step: held chord " << juce::String (steady, 3) << ", around the change " << juce::String (maxStep, 3)
              << ", level " << juce::String (rms (c.mono, sec / 2, sec), 3) << " -> " << juce::String (rms (c.mono, sec + sec / 4, 2 * sec), 3) << std::endl;
    check (c.finite && c.peak < 1.0f, "5-note chord stays below clipping");
    check (maxStep < 1.5f * steady + 0.02f, "no click when the chord changes (no bigger jumps than the held chord)");
    check (rms (c.mono, sec + sec / 4, 2 * sec) > 0.5f * rms (c.mono, sec / 2, sec), "the chord keeps sounding through the change (voices glide, not retrigger)");

    // Autopilot moves a held note by itself
    setParam (*glide, "Layer II On", "0");
    setParam (*glide, "Layer I Saw", "0");
    setParam (*glide, "Layer I Unison", "1");
    setParam (*glide, "Room Mix", "0");
    setParam (*glide, "Autopilot", "Octave Leaps");
    setParam (*glide, "Pilot Sync", "Free (Hz)");
    setParam (*glide, "Pilot Rate", "4");
    setParam (*glide, "Pilot Density", "1");
    const auto ap = renderAudio (*glide, { { 0, juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100) }, { 3 * sec, juce::MidiMessage::noteOff (1, 57) } }, 3 * sec);
    int moved = 0;
    for (int k = 2; k < 28; ++k)
        if (std::abs (1200.0 * std::log2 (pitchOf (ap.mono, sec * k / 10, 2400) / 220.0)) > 200.0) ++moved;
    std::cout << "  autopilot (Octave Leaps, 4 Hz): pitch away from A3 in " << moved << " of 26 windows" << std::endl;
    check (moved >= 3 && moved <= 23, "Autopilot moves a held note away and back");
    setParam (*glide, "Autopilot", "Off");

    // CPU: 16 voices, both layers, all effects
    setParam (*glide, "Voices", "16");
    setParam (*glide, "Layer II On", "1");
    setParam (*glide, "Layer I Saw", "0.8");
    setParam (*glide, "Layer I Unison", "3");
    setParam (*glide, "Layer II Unison", "3");
    setParam (*glide, "Ensemble Mix", "0.5");
    setParam (*glide, "Prism Mix", "0.3");
    setParam (*glide, "Room Mix", "0.3");
    std::vector<Event> big;
    for (int n = 0; n < 16; ++n) big.push_back ({ 0, juce::MidiMessage::noteOn (1, 40 + n * 3, (juce::uint8) 100) });
    const auto b = renderAudio (*glide, big, 4 * sec);
    std::cout << "  16 voices x 2 layers x 3 saws + FX: " << juce::String (b.cpu * 100.0, 1) << " % of one core, peak " << juce::String (b.peak, 2) << std::endl;
    check (b.finite && b.peak <= 1.0f, "16-voice chord stays finite and below clipping");
    check (b.cpu < 0.6, "16 voices run comfortably in real time");

    // Glide preset changes only the glide, sound preset only the sound
    juce::MemoryBlock state, state2;
    glide->getStateInformation (state);
    auto other = loadPlugin (GLIDECAT_VST3);
    other->setStateInformation (state.getData(), (int) state.getSize());
    other->getStateInformation (state2);
    check (state == state2 && state.getSize() > 100, "state save / restore round-trip (" + juce::String ((int) state.getSize()) + " bytes)");
}

void testTalkCatSinger()
{
#ifdef TALKCAT_RETIRED
    std::cout << "\nTalk-Cat: retired - it is the LEAD SINGER inside Sing-Cat now" << std::endl; return;
#endif
    std::cout << "\nTalk-Cat: singer with lyrics (piano roll + live)" << std::endl;
    auto talk = loadPlugin (TALKCAT_VST3);
    if (talk == nullptr) { ++failures; return; }
    TestPlayHead ph;
    prepare (*talk, ph);
    check (talk->getTotalNumOutputChannels() == 2, "stereo instrument output");
    for (auto [n, v] : { std::pair { "Vibrato Depth", "0" }, { "Pitch Drift", "0" }, { "Reverb Mix", "0" }, { "Scoop", "0" }, { "Overshoot", "0" },
                         { "Delay Mix", "0" } })
        setParam (*talk, n, v);

    // Score: the built-in demo song (Twinkle, C C G G A A G ...) plays with the Cubase transport (120 BPM = 0.5 s per beat)
    const int64_t sec = (int64_t) sampleRate;
    juce::AudioBuffer<float> audio (2, blockSize);
    std::vector<float> mono;
    double cpuStart = juce::Time::getMillisecondCounterHiRes();
    const int64_t length = 6 * sec;
    for (int64_t t = 0; t < length; t += blockSize)
    {
        ph.playing = t < 4 * sec;
        ph.ppq = (double) t / samplesPerBeat;
        audio.clear();
        juce::MidiBuffer midi;
        talk->processBlock (audio, midi);
        for (int i = 0; i < blockSize; ++i) mono.push_back (0.5f * (audio.getSample (0, i) + audio.getSample (1, i)));
    }
    const double cpu = (juce::Time::getMillisecondCounterHiRes() - cpuStart) / 1000.0 / 6.0;
    bool finite = true;
    for (auto v : mono) finite = finite && std::isfinite (v);
    auto at = [&] (double beat) { return (int64_t) (beat * samplesPerBeat); };
    const double fC = pitchOf (mono, at (0.45), 4800), fG = pitchOf (mono, at (2.45), 4800), fA = pitchOf (mono, at (4.45), 4800);
    std::cout << "  score: beat 1 " << juce::String (fC, 1) << " Hz (C4 261.6), beat 3 " << juce::String (fG, 1) << " Hz (G4 392), beat 5 "
              << juce::String (fA, 1) << " Hz (A4 440), level " << juce::String (rms (mono, at (2.2), at (2.8)), 3) << ", " << juce::String (cpu * 100.0, 1) << " % CPU" << std::endl;
    check (finite, "no NaN / Inf in the output");
    check (rms (mono, at (2.2), at (2.8)) > 0.02f, "the score is sung when Cubase plays");
    check (std::abs (1200.0 * std::log2 (fG / 392.0)) < 20.0 && std::abs (1200.0 * std::log2 (fA / 440.0)) < 20.0,
           "notes are sung at the right pitch, in time with the host");
    check (rms (mono, (int64_t) (5.3 * (double) sec), 6 * sec) < 1.0e-3f, "falls silent when the transport stops");

    // Live: MIDI notes sing the live lyrics
    setParam (*talk, "Play Mode", "Live MIDI");
    ph.playing = false;
    const auto live = renderAudio (*talk, { { 0, juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100) }, { sec, juce::MidiMessage::noteOff (1, 57) } }, 2 * sec);
    const double fLive = pitchOf (live.mono, sec / 2, 4800);
    std::cout << "  live A3: " << juce::String (fLive, 1) << " Hz, level " << juce::String (rms (live.mono, sec / 4, sec), 3) << std::endl;
    check (rms (live.mono, sec / 4, sec) > 0.02f && std::abs (1200.0 * std::log2 (fLive / 220.0)) < 20.0, "live MIDI note sings in tune");
    check (rms (live.mono, (int64_t) (1.8 * (double) sec), 2 * sec) < 1.0e-3f, "silent after the live note ends");
    check (live.midiOut == 0, "no MIDI output (it is an instrument)");

    // Every language + every voice preset stays finite and below clipping
    bool allOk = true;
    float worst = 0.0f;
    for (auto lang : { "English", "Slovak", "Japanese", "Cat" })
    {
        setParam (*talk, "Language", lang);
        for (int pr = 0; pr < talk->getNumPrograms(); pr += 3)
        {
            talk->setCurrentProgram (pr);
            setParam (*talk, "Play Mode", "Live MIDI");
            const auto r = renderAudio (*talk, { { 0, juce::MidiMessage::noteOn (1, 64, (juce::uint8) 110) }, { sec / 2, juce::MidiMessage::noteOff (1, 64) } }, sec);
            allOk = allOk && r.finite && r.peak <= 1.0f;
            worst = juce::jmax (worst, r.peak);
        }
    }
    check (allOk, "all languages and voice presets are finite and below clipping (peak " + juce::String (worst, 2) + ")");

    // CPU: double + 3 harmonies on the score
    setParam (*talk, "Play Mode", "Score + Live");
    for (auto [n, v] : { std::pair { "Harmony 1", "3rd above" }, { "Harmony 2", "5th below" }, { "Harmony 3", "Octave below" }, { "Double", "0.8" } })
        setParam (*talk, n, v);
    double start = juce::Time::getMillisecondCounterHiRes();
    for (int64_t t = 0; t < 4 * sec; t += blockSize)
    {
        ph.playing = true;
        ph.ppq = (double) t / samplesPerBeat;
        audio.clear();
        juce::MidiBuffer midi;
        talk->processBlock (audio, midi);
    }
    const double cpu5 = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0 / 4.0;
    std::cout << "  5 voices (lead + double + 3 harmonies): " << juce::String (cpu5 * 100.0, 1) << " % of one core" << std::endl;
    check (cpu5 < 0.5, "5 singing voices run comfortably in real time");

    juce::MemoryBlock state, state2;
    talk->getStateInformation (state);
    auto other = loadPlugin (TALKCAT_VST3);
    other->setStateInformation (state.getData(), (int) state.getSize());
    other->getStateInformation (state2);
    check (state == state2 && state.getSize() > 500, "state (incl. the score) save / restore round-trip (" + juce::String ((int) state.getSize()) + " bytes)");
}

//==============================================================================
struct LifeRun { std::vector<Event> notes; std::vector<float> mono; float peak = 0.0f; bool finite = true; double cpu = 0.0; std::vector<Event> all; };

LifeRun runLife (juce::AudioPluginInstance& p, TestPlayHead& ph, int64_t length, const std::vector<Event>& in = {}, int64_t startAt = 0)
{
    LifeRun r;
    juce::AudioBuffer<float> audio (2, blockSize);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int64_t t = startAt; t < startAt + length; t += blockSize)
    {
        ph.ppq = (double) t / samplesPerBeat;
        audio.clear();
        juce::MidiBuffer midi;
        for (const auto& e : in)
            if (e.time >= t && e.time < t + blockSize) midi.addEvent (e.msg, (int) (e.time - t));
        p.processBlock (audio, midi);
        for (const auto meta : midi)
        {
            r.all.push_back ({ t + meta.samplePosition, meta.getMessage() });
            if (meta.getMessage().isNoteOn()) r.notes.push_back ({ t + meta.samplePosition, meta.getMessage() });
        }
        for (int i = 0; i < blockSize; ++i)
        {
            const float l = audio.getSample (0, i), rr = audio.getSample (1, i);
            r.finite = r.finite && std::isfinite (l) && std::isfinite (rr);
            r.peak = juce::jmax (r.peak, std::abs (l), std::abs (rr));
            r.mono.push_back (0.5f * (l + rr));
        }
    }
    r.cpu = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0 / ((double) length / sampleRate);
    return r;
}

std::unique_ptr<juce::XmlElement> lifeWorldXml (juce::AudioPluginInstance& p)
{
    juce::MemoryBlock st;
    p.getStateInformation (st);
    auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
    if (xml != nullptr && xml->hasTagName ("VST3PluginState"))
        if (auto* comp = xml->getChildByName ("IComponent"))
        {
            juce::MemoryBlock inner;
            inner.fromBase64Encoding (comp->getAllSubText());
            xml = juce::AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
        }
    if (xml == nullptr) return nullptr;
    if (auto* w = xml->getChildByName ("WORLD")) return std::make_unique<juce::XmlElement> (*w);
    return nullptr;
}

void testLifeCat()
{
    std::cout << "\nLife-Cat: a tiny ecosystem that makes music" << std::endl;
    auto life = loadPlugin (LIFECAT_VST3);
    if (life == nullptr) { ++failures; return; }
    TestPlayHead ph;
    ph.playing = true;
    prepare (*life, ph);
    check (life->getTotalNumOutputChannels() == 2 && life->acceptsMidi() && life->producesMidi(), "stereo instrument with MIDI in and out");

    life->setCurrentProgram (0);          // Quiet Pond: C major pentatonic, 1/8 grid
    setParam (*life, "MIDI Out", "On");
    const int64_t sec = (int64_t) sampleRate;
    const auto r = runLife (*life, ph, 30 * sec);
    int inKey = 0, onGrid = 0;
    std::set<int> pitches;
    for (const auto& e : r.notes)
    {
        const int pc = e.msg.getNoteNumber() % 12;
        if (pc == 0 || pc == 2 || pc == 4 || pc == 7 || pc == 9) ++inKey;
        const auto m = e.time % 12000;
        if (m <= 1 || m >= 11999) ++onGrid;
        pitches.insert (e.msg.getNoteNumber());
    }
    const int n = (int) r.notes.size();
    std::cout << "  30 s: " << n << " notes, " << (int) pitches.size() << " different pitches, level " << juce::String (rms (r.mono, 0, 30 * sec), 3)
              << ", peak " << juce::String (r.peak, 2) << ", CPU " << juce::String (r.cpu * 100.0, 1) << " %" << std::endl;
    check (r.finite && r.peak < 1.0f, "own sound is finite and below clipping");
    check (rms (r.mono, 5 * sec, 30 * sec) > 0.01f, "the creatures are clearly audible");
    check (n >= 20 && pitches.size() >= 5, "the creatures sing a melody (MIDI out too)");
    check (inKey == n, "every note is in the key / scale (C major pentatonic)");
    check (onGrid == n, "every note lands on the 1/8 grid (On the Beat)");
    check (r.cpu < 0.3, "runs comfortably in real time");

    // MIDI out off: the notes still sounding get their note-offs, nothing hangs
    setParam (*life, "MIDI Out", "Off");
    const auto tail = runLife (*life, ph, 10 * sec, {}, 30 * sec);
    auto everything = r.all;
    for (auto& e : tail.all) everything.push_back (e);
    juce::String report;
    check (balanced (everything, report) && tail.notes.empty(), "turning MIDI Out off ends every note cleanly " + report);

    // Held chord: they only sing notes of the chord you hold
    life->setCurrentProgram (6);
    setParam (*life, "MIDI Out", "On");
    std::vector<Event> chord;
    for (int nn : { 48, 52, 55 }) chord.push_back ({ 0, juce::MidiMessage::noteOn (1, nn, (juce::uint8) 100) });
    const auto h = runLife (*life, ph, 15 * sec, chord);
    int chordTones = 0;
    for (const auto& e : h.notes) { const int pc = e.msg.getNoteNumber() % 12; if (pc == 0 || pc == 4 || pc == 7) ++chordTones; }
    std::cout << "  holding C-E-G: " << chordTones << " of " << (int) h.notes.size() << " notes are chord tones" << std::endl;
    check (! h.notes.empty() && chordTones == (int) h.notes.size(), "'Held chord' mode sings only the notes you hold");

    // Same world + same settings = same music
    auto a = loadPlugin (LIFECAT_VST3), b = loadPlugin (LIFECAT_VST3);
    TestPlayHead pa, pb;
    pa.playing = pb.playing = true;
    prepare (*a, pa); prepare (*b, pb);
    a->setCurrentProgram (1); b->setCurrentProgram (1);
    setParam (*a, "MIDI Out", "On"); setParam (*b, "MIDI Out", "On");
    const auto ra = runLife (*a, pa, 12 * sec), rb = runLife (*b, pb, 12 * sec);
    bool same = ra.notes.size() == rb.notes.size() && ! ra.notes.empty();
    for (size_t i = 0; same && i < ra.notes.size(); ++i)
        same = ra.notes[i].time == rb.notes[i].time && ra.notes[i].msg.getNoteNumber() == rb.notes[i].msg.getNoteNumber();
    check (same, "a world preset is deterministic (same seed -> same notes)");

    // Evolution: a fast, wild world grows many generations and keeps living
    life->setCurrentProgram (5);          // Evolution Lab
    setParam (*life, "Life Speed", "4");
    const auto ev = runLife (*life, ph, 120 * sec);
    auto w = lifeWorldXml (*life);
    const int gen = w != nullptr ? w->getIntAttribute ("gen") : -1;
    int alive = 0;
    std::set<juce::String> geneSets;
    if (w != nullptr) for (auto* c : w->getChildWithTagNameIterator ("C")) { geneSets.insert (c->getStringAttribute ("genes")); ++alive; }
    std::cout << "  Evolution Lab, 2 min at 4x: generation " << gen << ", births " << (w ? w->getIntAttribute ("births") : 0)
              << ", " << alive << " creatures alive, " << (int) geneSets.size() << " distinct genomes" << std::endl;
    check (ev.finite && ev.peak < 1.0f, "fast evolution stays finite and below clipping");
    check (gen >= 5, "creatures breed over many generations");
    check (alive >= 4 && geneSets.size() >= 4, "the ecosystem survives with varied genes");

    // Stress: a crowded world singing many long notes at once must stay clean (no clipping,
    // no jumps from the safety stage, no clicks from voice stealing) and run in real time
    {
        auto busy = loadPlugin (LIFECAT_VST3);
        TestPlayHead pb2;
        pb2.playing = true;
        prepare (*busy, pb2);
        busy->setCurrentProgram (1);          // Busy Garden
        for (auto [nm, val] : { std::pair { "Max Notes per Step", "12" }, { "Density", "1" }, { "Grid", "1/16" }, { "Release", "1" },
                                { "Max Population", "64" }, { "Food Growth", "1" }, { "Volume", "6" }, { "Reverb", "0.8" }, { "Delay", "0.6" } })
            setParam (*busy, nm, val);
        const auto st = runLife (*busy, pb2, 30 * sec);
        // a click = one sample step far bigger than the steps around it
        const size_t N = st.mono.size();
        std::vector<double> sq (N + 1, 0.0);
        for (size_t i = 1; i < N; ++i) { const double d = st.mono[i] - st.mono[i - 1]; sq[i + 1] = sq[i] + d * d; }
        int jumps = 0;
        float maxStep = 0.0f;
        for (size_t i = 200; i + 200 < N; ++i)
        {
            const float d = std::abs (st.mono[i] - st.mono[i - 1]);
            maxStep = juce::jmax (maxStep, d);
            const double local = std::sqrt ((sq[i + 128] - sq[i - 128]) / 256.0);
            if (d > 0.05f && d > 6.0 * local) ++jumps;
        }
        std::cout << "  crowded world, 12 notes per 1/16, long tails, +6 dB: " << (int) st.notes.size() << " notes, peak " << juce::String (st.peak, 3)
                  << ", level " << juce::String (rms (st.mono, 5 * sec, 30 * sec), 3) << ", largest sample step " << juce::String (maxStep, 3) << ", clicks " << jumps
                  << ", CPU " << juce::String (st.cpu * 100.0, 1) << " %" << std::endl;
        check (st.finite && st.peak <= 1.0f, "a crowded, loud world never clips (safety limiter)");
        check (jumps == 0, "no sudden jumps / clicks when many voices pile up");
        check (st.cpu < 0.35, "a crowded world still runs in real time");
    }

    // The new animals all sing, each on its own channel (pollinators 4, scavengers 5, swarms 7)
    {
        auto zoo = loadPlugin (LIFECAT_VST3);
        TestPlayHead pz;
        pz.playing = true;
        prepare (*zoo, pz);
        zoo->setCurrentProgram (1);           // Busy Garden: grazers, hunters, drifters, bees, snails, ants
        setParam (*zoo, "MIDI Out", "On");
        setParam (*zoo, "MIDI Channels", "One channel per kind (1-10)");
        const auto zr = runLife (*zoo, pz, 40 * sec);
        std::array<int, 17> perChannel {};
        for (const auto& e : zr.notes) ++perChannel[(size_t) juce::jlimit (0, 16, e.msg.getChannel())];
        std::cout << "  Busy Garden, notes per kind: grazers " << perChannel[1] << ", hunters " << perChannel[2] << ", drifters " << perChannel[3]
                  << ", pollinators " << perChannel[4] << ", scavengers " << perChannel[5] << ", swarms " << perChannel[7] << std::endl;
        check (perChannel[4] > 0 && perChannel[5] > 0 && perChannel[7] > 0, "pollinators, scavengers and swarms all sing (own MIDI channels)");
        check (zr.finite && zr.peak <= 1.0f, "seven kinds together stay clean");

        // a kind can be silenced
        setParam (*zoo, "Swarms Sing", "Off");
        const auto zq = runLife (*zoo, pz, 20 * sec, {}, 40 * sec);
        int swarmNotes = 0;
        for (const auto& e : zq.notes) swarmNotes += e.msg.getChannel() == 7 ? 1 : 0;
        check (swarmNotes == 0 && ! zq.notes.empty(), "Sing off silences just that kind");
    }

    // v3 animals: singers sing phrases, drummers keep a beat, builders build nests
    {
        auto v3 = loadPlugin (LIFECAT_VST3);
        TestPlayHead p3;
        p3.playing = true;
        prepare (*v3, p3);
        int birdsong = -1, woodpecker = -1;
        for (int i = 0; i < v3->getNumPrograms(); ++i)
        {
            if (v3->getProgramName (i) == "Birdsong Morning") birdsong = i;
            if (v3->getProgramName (i) == "Woodpecker Groove") woodpecker = i;
        }
        check (birdsong >= 0 && woodpecker >= 0, "new worlds: Birdsong Morning, Woodpecker Groove ...");
        v3->setCurrentProgram (juce::jmax (0, birdsong));
        setParam (*v3, "MIDI Out", "On");
        setParam (*v3, "MIDI Channels", "One channel per kind (1-10)");
        const auto br = runLife (*v3, p3, 60 * sec);
        std::array<std::vector<int64_t>, 17> times;
        for (const auto& e : br.notes) times[(size_t) juce::jlimit (0, 16, e.msg.getChannel())].push_back (e.time);
        // a phrase: at least 3 singer notes, each within a beat of the one before
        int longestRun = 0, run = 1;
        for (size_t i = 1; i < times[8].size(); ++i)
        {
            run = times[8][i] - times[8][i - 1] <= (int64_t) samplesPerBeat ? run + 1 : 1;
            longestRun = juce::jmax (longestRun, run);
        }
        auto w3 = lifeWorldXml (*v3);
        int nests = 0;
        if (w3 != nullptr)
            for (const auto& tok : juce::StringArray::fromTokens (w3->getStringAttribute ("nests"), " ", ""))
                nests += tok.startsWith ("1,") ? 1 : 0;
        std::cout << "  Birdsong Morning, 60 s: singer notes " << (int) times[8].size() << " (longest phrase " << longestRun << "), drummer notes "
                  << (int) times[9].size() << ", builder notes " << (int) times[10].size() << ", nests built " << nests << std::endl;
        check (longestRun >= 3, "singers sing melodic phrases (several notes in a row)");
        check (! times[10].empty(), "builders sing too");
        check (nests >= 1, "builders build nests");
        check (br.finite && br.peak <= 1.0f, "ten kinds together stay clean");

        v3->setCurrentProgram (juce::jmax (0, woodpecker));
        setParam (*v3, "MIDI Out", "On");
        setParam (*v3, "MIDI Channels", "One channel per kind (1-10)");
        const auto dr = runLife (*v3, p3, 30 * sec, {}, 60 * sec);
        int drumNotes = 0, drumOnGrid = 0;
        for (const auto& e : dr.notes)
            if (e.msg.getChannel() == 9) { ++drumNotes; const auto m = e.time % 6000; drumOnGrid += (m <= 1 || m >= 5999 || dr.notes.empty()) ? 1 : 0; }
        std::cout << "  Woodpecker Groove, 30 s: " << drumNotes << " drummer hits" << std::endl;
        check (drumNotes >= 20, "drummers drum steadily");
    }

    // v4: fruit trees drop fruit, sounds Choir / Flute / Glass play cleanly
    {
        auto orch = loadPlugin (LIFECAT_VST3);
        TestPlayHead po;
        po.playing = true;
        prepare (*orch, po);
        int orchard = -1, glass = -1, whales = -1;
        for (int i = 0; i < orch->getNumPrograms(); ++i)
        {
            if (orch->getProgramName (i) == "Orchard") orchard = i;
            if (orch->getProgramName (i) == "Glass Garden") glass = i;
            if (orch->getProgramName (i) == "Whale Choir") whales = i;
        }
        check (orchard >= 0 && glass >= 0 && whales >= 0, "new worlds: Orchard, Glass Garden, Whale Choir ...");
        orch->setCurrentProgram (juce::jmax (0, orchard));
        runLife (*orch, po, 40 * sec);
        auto wo = lifeWorldXml (*orch);
        int trees = 0, fruit = 0;
        if (wo != nullptr)
        {
            trees = juce::StringArray::fromTokens (wo->getStringAttribute ("trees"), " ", "").size();
            for (const auto& tok : juce::StringArray::fromTokens (wo->getStringAttribute ("plants"), " ", ""))
                fruit += tok.endsWith (",1") ? 1 : 0;
        }
        std::cout << "  Orchard after 40 s: " << trees << " fruit trees, " << fruit << " fruit on the ground" << std::endl;
        check (trees == 6 && fruit >= 3, "fruit trees grow and drop fruit");
        for (int pr : { glass, whales })
        {
            orch->setCurrentProgram (juce::jmax (0, pr));
            const auto r = runLife (*orch, po, 20 * sec, {}, 40 * sec);
            std::cout << "  " << orch->getProgramName (pr) << ": level " << juce::String (rms (r.mono, 5 * sec, 20 * sec), 3) << ", peak " << juce::String (r.peak, 2) << std::endl;
            check (r.finite && r.peak <= 1.0f && rms (r.mono, 5 * sec, 20 * sec) > 0.005f, orch->getProgramName (pr) + " (new sound types) is audible and clean");
        }
    }

    // You can hear the weather: rain with every creature silent
    {
        auto wet = loadPlugin (LIFECAT_VST3);
        TestPlayHead pw;
        pw.playing = true;
        prepare (*wet, pw);
        for (const auto& n : { "Grazers", "Hunters", "Drifters", "Pollinators", "Scavengers", "Giants", "Swarms", "Singers", "Drummers", "Builders" }) setParam (*wet, juce::String (n) + " Sing", "Off");
        setParam (*wet, "Weather", "Rain");
        setParam (*wet, "Weather Sounds", "1");
        const auto rainy = runLife (*wet, pw, 12 * sec);
        setParam (*wet, "Weather Sounds", "0");
        const auto dry = runLife (*wet, pw, 6 * sec, {}, 12 * sec);
        const float rainLevel = rms (rainy.mono, 8 * sec, 12 * sec), dryLevel = rms (dry.mono, 4 * sec, 6 * sec);
        std::cout << "  rain sound level " << juce::String (rainLevel, 4) << ", with weather sounds off " << juce::String (dryLevel, 5) << std::endl;
        check (rainy.finite && rainLevel > 0.003f && dryLevel < rainLevel * 0.2f, "rain can be heard (and turned off)");
    }

    // Save / load keeps the whole world (creatures, genes, walls)
    juce::MemoryBlock st;
    life->getStateInformation (st);
    auto restored = loadPlugin (LIFECAT_VST3);
    TestPlayHead pr;
    prepare (*restored, pr);
    restored->setStateInformation (st.getData(), (int) st.getSize());
    auto w2 = lifeWorldXml (*restored);
    check (w != nullptr && w2 != nullptr && w->isEquivalentTo (w2.get(), false),
           "save / load restores the world exactly (" + juce::String ((int) st.getSize()) + " bytes)");
}

//==============================================================================
/** Sets a Cat Link switch (catLinkOn / catLinkKey / catLinkChords / catLinkLife) through the plug-in state, like a saved project would. */
void setLinkOption (juce::AudioPluginInstance& p, const juce::String& option, bool on)
{
    juce::MemoryBlock st;
    p.getStateInformation (st);
    auto outer = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
    if (outer == nullptr || ! outer->hasTagName ("VST3PluginState")) { ++failures; return; }
    auto* comp = outer->getChildByName ("IComponent");
    juce::MemoryBlock inner;
    inner.fromBase64Encoding (comp->getAllSubText());
    auto xml = juce::AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
    if (xml == nullptr) { ++failures; return; }
    if (auto* params = xml->getChildByName ("PARAMS")) params->setAttribute (option, on ? 1 : 0);
    juce::MemoryBlock newInner;
    juce::AudioProcessor::copyXmlToBinary (*xml, newInner);
    comp->deleteAllTextElements();
    comp->addTextElement (newInner.toBase64Encoding());
    juce::MemoryBlock newOuter;
    juce::AudioProcessor::copyXmlToBinary (*outer, newOuter);
    p.setStateInformation (newOuter.getData(), (int) newOuter.getSize());
}

void pumpMessages (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

void testCatLink2()
{
#ifdef TALKCAT_RETIRED
    std::cout << "\nCat Link 2: skipped (it used Talk-Cat, now inside Sing-Cat)" << std::endl; return;
#endif
    std::cout << "\nCat Link: key, chords and Life-Cat events between Cats" << std::endl;
    auto chord = loadPlugin (CHORDCAT_VST3), life = loadPlugin (LIFECAT_VST3), talk = loadPlugin (TALKCAT_VST3), drum = loadPlugin (DRUMCAT_VST3);
    if (chord == nullptr || life == nullptr || talk == nullptr || drum == nullptr) { ++failures; return; }
    TestPlayHead ph;
    ph.playing = true;
    for (auto* pl : { chord.get(), life.get(), talk.get(), drum.get() }) prepare (*pl, ph);
    pumpMessages (400);

    // ---- key + scale: change it in Chord-Cat, Life-Cat and Talk-Cat follow
    setParam (*chord, "Scale", "Natural Minor");
    setParam (*chord, "Key", "D");
    pumpMessages (600);
    std::cout << "  Chord-Cat set to " << paramText (*chord, "Key") << " " << paramText (*chord, "Scale") << "  ->  Life-Cat " << paramText (*life, "Key") << " "
              << paramText (*life, "Scale") << ",  Talk-Cat " << paramText (*talk, "Key") << " " << paramText (*talk, "Scale") << std::endl;
    check (paramText (*life, "Key") == "D" && paramText (*life, "Scale") == "Natural Minor", "Life-Cat follows Chord-Cat's key and scale");
    check (paramText (*talk, "Key") == "D" && paramText (*talk, "Scale") == "Minor", "Talk-Cat follows too (nearest of its own scales)");
    setParam (*life, "Key", "G");
    pumpMessages (600);
    check (paramText (*chord, "Key") == "G" && paramText (*talk, "Key") == "G", "and the other way round: Life-Cat's key change reaches the others");

    // ---- chords: Chord-Cat plays, Life-Cat (Held chord mode) sings those notes - no MIDI routing
    setLinkOption (*life, "catLinkChords", true);
    pumpMessages (300);
    setParam (*life, "Notes From", "Held chord");
    setParam (*life, "MIDI Out", "On");
    const int64_t sec = (int64_t) sampleRate;
    std::vector<Event> keys { { 0, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100) }, { 8 * sec, juce::MidiMessage::noteOff (1, 60) } };
    std::set<int> chordPcs, lifePcs;
    int lifeNotes = 0;
    for (int64_t t = 0; t < 8 * sec; t += blockSize)
    {
        ph.ppq = (double) t / samplesPerBeat;
        for (auto& e : runBlock (*chord, keys, t)) if (e.msg.isNoteOn()) chordPcs.insert (e.msg.getNoteNumber() % 12);
        for (auto& e : runBlock (*life, {}, t)) if (e.msg.isNoteOn() && t > sec) { lifePcs.insert (e.msg.getNoteNumber() % 12); ++lifeNotes; }
    }
    bool inside = ! lifePcs.empty();
    for (int pc : lifePcs) inside = inside && chordPcs.count (pc) > 0;
    juce::String a, b;
    for (int pc : chordPcs) a << pc << " ";
    for (int pc : lifePcs) b << pc << " ";
    std::cout << "  Chord-Cat pitch classes { " << a << "},  Life-Cat sang " << lifeNotes << " notes on { " << b << "}" << std::endl;
    check (inside, "Life-Cat sings Chord-Cat's chord through Cat Link (no MIDI routing)");

    // ---- Life-Cat events: Drum-Cat answers births / deaths with extra hits
    auto countDrum = [&] (bool react)
    {
        auto d = loadPlugin (DRUMCAT_VST3);
        auto l = loadPlugin (LIFECAT_VST3);
        TestPlayHead p2;
        p2.playing = true;
        prepare (*d, p2); prepare (*l, p2);
        pumpMessages (300);
        setLinkOption (*d, "catLinkLife", react);
        l->setCurrentProgram (5);                                // Evolution Lab: lots of births and deaths
        setParam (*l, "Life Speed", "4");
        pumpMessages (300);
        int n = 0;
        for (int64_t t = 0; t < 20 * sec; t += blockSize)
        {
            p2.ppq = (double) t / samplesPerBeat;
            runBlock (*l, {}, t);
            for (auto& e : runBlock (*d, {}, t)) n += e.msg.isNoteOn() ? 1 : 0;
        }
        return n;
    };
    const int plain = countDrum (false), reacting = countDrum (true);
    std::cout << "  Drum-Cat hits in 20 s: " << plain << " alone, " << reacting << " answering Life-Cat" << std::endl;
    check (reacting > plain, "Drum-Cat answers Life-Cat's births and deaths");
}

/** Echo-Cat: the audio effect loads as a VST3 effect, and a click comes back as an echo on time. */
void testEchoCat()
{
    std::cout << "\n== Echo-Cat ==" << std::endl;
    auto echo = loadPlugin (ECHOCAT_VST3);
    if (echo == nullptr) { ++failures; return; }
    check (echo->getTotalNumInputChannels() >= 1 && echo->getTotalNumOutputChannels() == 2, "Echo-Cat is an audio effect (audio in and out; MIDI in only for the mod wheel)");
    check (echo->getNumPrograms() >= 12, "Echo-Cat has its presets as programs");
    echo->setCurrentProgram (0);                         // Dotted Eighth: 1/8 dotted = 375 ms at 120 BPM
    echo->prepareToPlay (sampleRate, blockSize);
    const int total = (int) (sampleRate * 1.2);
    juce::AudioBuffer<float> all (2, total);
    all.clear();
    all.setSample (0, 64, 1.0f);
    all.setSample (1, 64, 1.0f);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += blockSize)
    {
        const int n = juce::jmin (blockSize, total - pos);
        juce::AudioBuffer<float> block (2, n);
        for (int ch = 0; ch < 2; ++ch) block.copyFrom (ch, 0, all, ch, pos, n);
        echo->processBlock (block, midi);
        for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, pos, block, ch, 0, n);
    }
    int best = 2000;
    float bestV = 0.0f;
    for (int i = 2000; i < total; ++i)
        if (std::abs (all.getSample (0, i)) + std::abs (all.getSample (1, i)) > bestV) { bestV = std::abs (all.getSample (0, i)) + std::abs (all.getSample (1, i)); best = i; }
    const int expect = 64 + (int) std::round (0.375 * sampleRate);
    std::cout << "  echo at sample " << best << " (expected " << expect << "), level " << bestV << std::endl;
    check (std::abs (best - expect) < 8 && bestV > 0.2f, "Echo-Cat: a click comes back after 375 ms (1/8 dotted at 120 BPM)");
    echo->releaseResources();
}

/** Micro-Cat: loads as a VST3, its programs are the tunings, a note comes out as an MPE note with the tuning's bend. */
void testMicroCat()
{
    std::cout << "\n== Micro-Cat ==" << std::endl;
    auto micro = loadPlugin (MICROCAT_VST3);
    if (micro == nullptr) { ++failures; return; }
    check (micro->acceptsMidi() && micro->producesMidi(), "Micro-Cat takes and sends MIDI");
    int ji = -1;
    for (int i = 0; i < micro->getNumPrograms(); ++i) if (micro->getProgramName (i) == "Just intonation (5-limit)") ji = i;
    check (micro->getNumPrograms() >= 35 && ji >= 0, "Micro-Cat has its tunings as programs (" + juce::String (micro->getNumPrograms()) + ")");
    if (ji >= 0) micro->setCurrentProgram (ji);
    micro->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (juce::jmax (1, micro->getTotalNumOutputChannels()), blockSize);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 10);
    micro->processBlock (audio, midi);
    int channel = -1, bend = -1, noteCh = -1;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isPitchWheel() && m.getChannel() >= 2) { channel = m.getChannel(); bend = m.getPitchWheelValue(); }
        if (m.isNoteOn() && m.getNoteNumber() == 64) noteCh = m.getChannel();
    }
    std::cout << "  E4 in just intonation: channel " << noteCh << ", bend " << bend << std::endl;
    check (noteCh >= 2 && noteCh == channel && bend > 8100 && bend < 8192, "Micro-Cat: E4 goes out on its own MPE channel, 13.7 cents low");
    micro->releaseResources();
}

/** Hum-Cat: loads as a VST3 audio effect that sends MIDI, lets the voice through, and has its styles as programs. */
void testHumCat()
{
    std::cout << "\n== Hum-Cat ==" << std::endl;
    auto hum = loadPlugin (HUMCAT_VST3);
    if (hum == nullptr) { ++failures; return; }
    check (hum->producesMidi() && hum->getTotalNumInputChannels() >= 1, "Hum-Cat sits on an audio track (input) and sends MIDI");
    check (hum->getNumPrograms() == 7 && hum->getProgramName (0) == "Pop Song", "Hum-Cat has its styles as programs");
    hum->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (juce::jmax (2, hum->getTotalNumOutputChannels()), blockSize);
    for (int i = 0; i < blockSize; ++i) audio.setSample (0, i, 0.3f * std::sin (i * 0.05f));
    audio.copyFrom (1, 0, audio, 0, 0, blockSize);
    juce::MidiBuffer midi;
    hum->processBlock (audio, midi);
    check (std::abs (audio.getSample (0, 100) - 0.3f * std::sin (100 * 0.05f)) < 1e-4f && midi.isEmpty(), "Hum-Cat: the voice passes through, no MIDI before it heard anything");
    hum->releaseResources();
}

/** Glitch-Cat: loads as a VST3 instrument, a note makes sound, it has its presets. */
void testGlitchCat()
{
    std::cout << "\n== Glitch-Cat ==" << std::endl;
    auto gl = loadPlugin (GLITCHCAT_VST3);
    if (gl == nullptr) { ++failures; return; }
    check (gl->acceptsMidi() && gl->getTotalNumOutputChannels() == 2, "Glitch-Cat is an instrument (MIDI in, stereo out)");
    check (gl->getNumPrograms() == 12 && gl->getProgramName (0) == "Firefly Dream", "Glitch-Cat has its 12 presets");
    gl->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (juce::jmax (2, gl->getTotalNumOutputChannels()), blockSize);
    float peakLevel = 0.0f;
    bool finite = true;
    for (int b = 0; b < 200; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        audio.clear();
        gl->processBlock (audio, midi);
        peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
        for (int i = 0; i < blockSize; ++i) finite &= std::isfinite (audio.getSample (0, i));
    }
    check (finite && peakLevel > 0.02f && peakLevel <= 1.0f, "Glitch-Cat: a note makes the bugs sound");
    gl->releaseResources();
}

/** Molten: loads as a VST3 audio effect, reports its latency, melts a sound without making it louder. */
void testMolten()
{
#ifdef MOLTEN_RETIRED
    std::cout << "\nMolten: retired - it is the MELT section inside Echo-Cat now" << std::endl; return;
#endif
    std::cout << "\n== Molten ==" << std::endl;
    auto fx = loadPlugin (MOLTEN_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (fx->getTotalNumInputChannels() == 2 && fx->getTotalNumOutputChannels() == 2, "Molten is a stereo audio effect");
    check (fx->getNumPrograms() == 13 && fx->getProgramName (0) == "Warm Glow", "Molten has its 13 presets");
    fx->setCurrentProgram (0);
    fx->prepareToPlay (sampleRate, blockSize);
    check (fx->getLatencySamples() > 0, "Molten tells the host its latency (" + juce::String (fx->getLatencySamples()) + " samples)");
    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    float peakLevel = 0.0f;
    bool finite = true;
    double ph = 0.0;
    for (int b = 0; b < 400; ++b)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const float v = 0.3f * (float) std::sin (ph);
            ph += juce::MathConstants<double>::twoPi * 110.0 / sampleRate;
            audio.setSample (0, i, v); audio.setSample (1, i, v);
        }
        fx->processBlock (audio, midi);
        if (b > 100) peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
        for (int i = 0; i < blockSize; ++i) finite &= std::isfinite (audio.getSample (0, i));
    }
    check (finite && peakLevel > 0.05f && peakLevel <= 1.0f, "Molten: a bass goes in, a melted bass comes out (peak " + juce::String (peakLevel, 2) + ")");
    fx->releaseResources();
}

/** Swarm: loads as a VST3 audio effect, a sound goes in and a swarm comes out, silence stays silent. */
void testSwarm()
{
    std::cout << "\n== Swarm ==" << std::endl;
    auto fx = loadPlugin (SWARM_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (fx->getTotalNumInputChannels() == 2 && fx->getTotalNumOutputChannels() == 2, "Swarm is a stereo audio effect");
    check (fx->getNumPrograms() == 35 && fx->getProgramName (0) == "Night Choir", "Swarm has its 35 presets");
    fx->setCurrentProgram (0);
    fx->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    float peakLevel = 0.0f, silentPeak = 0.0f;
    bool finite = true;
    double ph = 0.0;
    for (int b = 0; b < 1300; ++b)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const float v = b < 300 ? 0.3f * (float) std::sin (ph) : 0.0f;
            ph += juce::MathConstants<double>::twoPi * 330.0 / sampleRate;
            audio.setSample (0, i, v); audio.setSample (1, i, v);
        }
        fx->processBlock (audio, midi);
        if (b > 100 && b < 300) peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
        if (b > 1280) silentPeak = juce::jmax (silentPeak, audio.getMagnitude (0, blockSize));
        for (int i = 0; i < blockSize; ++i) finite &= std::isfinite (audio.getSample (0, i));
    }
    check (finite && peakLevel > 0.05f && peakLevel <= 1.0f, "Swarm: a tone goes in, a swarm comes out (peak " + juce::String (peakLevel, 2) + ")");
    check (silentPeak < 0.05f, "Swarm: after the sound stops it fades away (" + juce::String (silentPeak, 4) + ")");
    fx->releaseResources();
}

/** Vortex: loads as a VST3 audio effect, a tone goes in and spins, the Shepard tone of its own plays from silence. */
void testVortex()
{
    std::cout << "\n== Vortex ==" << std::endl;
    auto fx = loadPlugin (VORTEX_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (fx->getTotalNumInputChannels() == 2 && fx->getTotalNumOutputChannels() == 2, "Vortex is a stereo audio effect");
    check (fx->getNumPrograms() == 24 && fx->getProgramName (0) == "Endless Rise", "Vortex has its 24 presets");
    for (int pass = 0; pass < 2; ++pass)
    {
        fx->setCurrentProgram (pass == 0 ? 0 : 21);          // Endless Rise with a tone, then Shepard Tone from silence
        fx->prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> audio (2, blockSize);
        juce::MidiBuffer midi;
        float peakLevel = 0.0f;
        bool finite = true;
        double ph = 0.0;
        for (int b = 0; b < 300; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const float v = pass == 0 ? 0.3f * (float) std::sin (ph) : 0.0f;
                ph += juce::MathConstants<double>::twoPi * 220.0 / sampleRate;
                audio.setSample (0, i, v); audio.setSample (1, i, v);
            }
            fx->processBlock (audio, midi);
            if (b > 100) peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
            for (int i = 0; i < blockSize; ++i) finite &= std::isfinite (audio.getSample (0, i));
        }
        check (finite && peakLevel > 0.05f && peakLevel <= 1.0f,
               juce::String (pass == 0 ? "Vortex: a tone goes in and spins (peak " : "Vortex: its own Shepard tone plays from silence (peak ") + juce::String (peakLevel, 2) + ")");
        fx->releaseResources();
    }
}

/** Poly Board: a stereo effect; every preset passes a saw through, clean. */
/** Gate-Cat: a stereo effect that chops a steady sound into on / off steps. */
void testGateCat()
{
#ifdef GATECAT_RETIRED
    std::cout << "\nGate-Cat: retired - it is the GATE section inside Chop-Cat now" << std::endl; return;
#endif
    std::cout << "\n== Gate-Cat ==" << std::endl;
    auto fx = loadPlugin (GATECAT_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (! fx->getPluginDescription().isInstrument && fx->getTotalNumInputChannels() == 2, "Gate-Cat is a stereo effect");
    check (fx->getNumPrograms() == 16 && fx->getProgramName (0) == "Trance Pulse", "Gate-Cat has its 16 presets");
    fx->setCurrentProgram (0);
    fx->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float lo = 1.0f, hi = 0.0f;
    for (int b = 0; b < 200; ++b)
    {
        for (int i = 0; i < blockSize; ++i) { audio.setSample (0, i, 0.4f); audio.setSample (1, i, 0.4f); }
        juce::MidiBuffer midi;
        fx->processBlock (audio, midi);
        if (b > 20) { lo = juce::jmin (lo, audio.getMagnitude (0, blockSize)); hi = juce::jmax (hi, audio.getMagnitude (0, blockSize)); }
    }
    check (hi > 0.2f && hi <= 1.0f && lo < hi * 0.5f, "Gate-Cat chops a steady sound (" + juce::String (lo, 2) + " .. " + juce::String (hi, 2) + ")");
    fx->releaseResources();
}

/** Chop-Cat: an effect that takes MIDI keys - a held key (D = REPEAT 1/32) glitches the sound. */
void testChopCat()
{
    std::cout << "\n== Chop-Cat ==" << std::endl;
    auto fx = loadPlugin (CHOPCAT_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (! fx->getPluginDescription().isInstrument && fx->getTotalNumInputChannels() == 2, "Chop-Cat is a stereo effect");
    check (fx->acceptsMidi(), "Chop-Cat takes MIDI (its pads)");
    check (fx->getNumPrograms() == 24 && fx->getProgramName (0) == "Clean (pads only)", "Chop-Cat has its 24 presets");
    fx->setCurrentProgram (0);
    fx->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float changed = 0.0f, through = 0.0f;
    juce::Random r (4);
    for (int b = 0; b < 400; ++b)
    {
        float in[2048];
        for (int i = 0; i < blockSize; ++i) { in[i] = (r.nextFloat() - 0.5f) * 0.5f; audio.setSample (0, i, in[i]); audio.setSample (1, i, in[i]); }
        juce::MidiBuffer midi;
        if (b == 200) midi.addEvent (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 100), 0);
        fx->processBlock (audio, midi);
        float d = 0.0f;
        for (int i = 0; i < blockSize; ++i) d = juce::jmax (d, std::abs (audio.getSample (0, i) - in[i]));
        if (b > 20 && b < 190) through = juce::jmax (through, d);
        if (b > 240) changed = juce::jmax (changed, d);
    }
    check (through < 0.05f && changed > 0.1f, "Chop-Cat passes the sound, then a MIDI key glitches it (" + juce::String (through, 3) + " / " + juce::String (changed, 2) + ")");
    fx->releaseResources();
}

/** Master-Cat: a mastering effect with latency - a quiet noise comes out louder, never over -1 dB. */
void testMasterCat()
{
    std::cout << "\n== Master-Cat ==" << std::endl;
    auto fx = loadPlugin (MASTERCAT_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (! fx->getPluginDescription().isInstrument && fx->getTotalNumInputChannels() == 2, "Master-Cat is a stereo effect");
    check (fx->getNumPrograms() == 13 && fx->getProgramName (0) == "Start Here (gentle)", "Master-Cat has its 13 presets");
    fx->setCurrentProgram (8);    // Loud & Proud
    fx->prepareToPlay (sampleRate, blockSize);
    check (fx->getLatencySamples() > 0, "Master-Cat reports its look-ahead latency (" + juce::String (fx->getLatencySamples()) + " samples)");
    juce::AudioBuffer<float> audio (juce::jmax (2, fx->getTotalNumInputChannels(), fx->getTotalNumOutputChannels()), blockSize);
    audio.clear();
    juce::Random r (2);
    float inPk = 0.0f, outPk = 0.0f;
    for (int b = 0; b < 400; ++b)
    {
        for (int i = 0; i < blockSize; ++i) { const float x = (r.nextFloat() - 0.5f) * 0.2f; inPk = juce::jmax (inPk, std::abs (x)); audio.setSample (0, i, x); audio.setSample (1, i, x * 0.9f); }
        juce::MidiBuffer midi;
        fx->processBlock (audio, midi);
        if (b > 20) outPk = juce::jmax (outPk, audio.getMagnitude (0, 0, blockSize), audio.getMagnitude (1, 0, blockSize));
    }
    check (outPk > inPk * 2.0f && outPk <= 0.8913f, "Master-Cat makes it louder and stays under -1 dB (peak " + juce::String (juce::Decibels::gainToDecibels (outPk), 2) + " dB)");
    fx->releaseResources();
}

/** Pinball-Cat: an instrument that plays by itself (the balls) and sends its notes as MIDI. */
void testPinballCat()
{
    std::cout << "\n== Pinball-Cat ==" << std::endl;
    auto syn = loadPlugin (PINBALLCAT_VST3);
    if (syn == nullptr) { ++failures; return; }
    check (syn->getPluginDescription().isInstrument && syn->getTotalNumOutputChannels() == 2 && syn->producesMidi(), "Pinball-Cat is a stereo instrument that sends MIDI");
    check (syn->getNumPrograms() == 12 && syn->getProgramName (0) == "Arcade Night", "Pinball-Cat has its 12 presets");
    syn->setCurrentProgram (0);
    syn->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float pk = 0.0f; int notes = 0;
    for (int b = 0; b < (int) (sampleRate * 6 / blockSize); ++b)
    {
        juce::MidiBuffer midi;
        audio.clear();
        syn->processBlock (audio, midi);
        for (const auto m : midi) notes += m.getMessage().isNoteOn() ? 1 : 0;
        pk = juce::jmax (pk, audio.getMagnitude (0, blockSize));
    }
    check (pk > 0.01f && pk <= 1.0f && notes > 5, "Pinball-Cat plays by itself: " + juce::String (notes) + " notes in 6 s (peak " + juce::String (pk, 2) + ")");
    syn->releaseResources();
}

/** Fat-Cat: a poly synth - a chord sounds, 141 presets. */
void testFatCat()
{
    std::cout << "\n== Fat-Cat ==" << std::endl;
    auto syn = loadPlugin (FATCAT_VST3);
    if (syn == nullptr) { ++failures; return; }
    check (syn->getPluginDescription().isInstrument && syn->getTotalNumOutputChannels() == 2, "Fat-Cat is a stereo instrument");
    check (syn->getNumPrograms() == 141 && syn->getProgramName (0) == "Bass: Fat Saw Bass", "Fat-Cat has its 141 presets");
    syn->setCurrentProgram (20);
    syn->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float pk = 0.0f;
    for (int b = 0; b < (int) (sampleRate * 2 / blockSize); ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0) for (int n : { 48, 55, 64 }) midi.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
        audio.clear();
        syn->processBlock (audio, midi);
        pk = juce::jmax (pk, audio.getMagnitude (0, blockSize));
    }
    check (pk > 0.02f && pk <= 1.0f, "Fat-Cat plays a fat pad chord (peak " + juce::String (pk, 2) + ")");
    syn->releaseResources();
}

/** Halo-Cat: an instrument - one key held sings a chord with bells. */
void testHaloCat()
{
    std::cout << "\n== Halo-Cat ==" << std::endl;
    auto syn = loadPlugin (HALOCAT_VST3);
    if (syn == nullptr) { ++failures; return; }
    check (syn->getPluginDescription().isInstrument && syn->getTotalNumOutputChannels() == 2, "Halo-Cat is a stereo instrument");
    check (syn->getNumPrograms() == 12 && syn->getProgramName (0) == "Halo", "Halo-Cat has its 12 presets");
    syn->setCurrentProgram (0);
    syn->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float pk = 0.0f;
    for (int b = 0; b < 300; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        audio.clear();
        syn->processBlock (audio, midi);
        pk = juce::jmax (pk, audio.getMagnitude (0, blockSize));
    }
    check (pk > 0.01f && pk <= 1.0f, "Halo-Cat sings a held key (peak " + juce::String (pk, 2) + ")");
    syn->releaseResources();
}

/** Hero-Cat: an instrument that also sends notes - one key with Chord Lock plays a chord and sends it as MIDI. */
void testHeroCat()
{
    std::cout << "\n== Hero-Cat ==" << std::endl;
    auto syn = loadPlugin (HEROCAT_VST3);
    if (syn == nullptr) { ++failures; return; }
    check (syn->getPluginDescription().isInstrument && syn->getTotalNumOutputChannels() == 2, "Hero-Cat is a stereo instrument");
    check (syn->producesMidi(), "Hero-Cat can send MIDI");
    check (syn->getNumPrograms() == 16 && syn->getProgramName (0) == "Hero Theme", "Hero-Cat has its 16 presets");
    syn->setCurrentProgram (4);    // Rainy Tokyo Guitar: Chord Lock (7ths) + strum
    syn->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float pk = 0.0f;
    int sent = 0;
    for (int b = 0; b < 300; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        audio.clear();
        syn->processBlock (audio, midi);
        for (const auto m : midi) sent += m.getMessage().isNoteOn() ? 1 : 0;
        pk = juce::jmax (pk, audio.getMagnitude (0, blockSize));
    }
    check (pk > 0.01f && pk <= 1.0f, "Hero-Cat plays a held key (peak " + juce::String (pk, 2) + ")");
    check (sent == 4, "Hero-Cat sends the 4-note chord as MIDI (" + juce::String (sent) + ")");
    syn->releaseResources();
}

void testPolyBoard()
{
    std::cout << "\n== Poly Board ==" << std::endl;
    auto fx = loadPlugin (POLYBOARD_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (! fx->getPluginDescription().isInstrument && fx->getTotalNumInputChannels() == 2, "Poly Board is a stereo effect");
    check (fx->getNumPrograms() == 12, "Poly Board has its 12 presets");
    for (int prog : { 0, 1, 9 })
    {
        fx->setCurrentProgram (prog);
        fx->prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> audio (2, blockSize);
        float pk = 0.0f;
        double ph = 0.0;
        for (int b = 0; b < 100; ++b)
        {
            for (int i = 0; i < blockSize; ++i) { const float x = (float) (0.4 * (2.0 * std::fmod (ph, 1.0) - 1.0)); ph += 110.0 / sampleRate; audio.setSample (0, i, x); audio.setSample (1, i, x); }
            juce::MidiBuffer midi;
            fx->processBlock (audio, midi);
            pk = juce::jmax (pk, audio.getMagnitude (0, blockSize));
        }
        check (pk > 0.01f && pk <= 1.0f, "Poly Board '" + fx->getProgramName (prog) + "' passes the sound (peak " + juce::String (pk, 2) + ")");
        fx->releaseResources();
    }
}

/** Crypt: an instrument that plays; Crypt FX: an effect that turns a sine into steps. */
void testCrypt()
{
    std::cout << "\n== Crypt / Crypt FX ==" << std::endl;
    auto syn = loadPlugin (CRYPT_VST3);
    if (syn == nullptr) { ++failures; return; }
    check (syn->getPluginDescription().isInstrument && syn->getTotalNumOutputChannels() == 2, "Crypt is a stereo instrument");
    check (syn->getNumPrograms() == 31 && syn->getProgramName (0) == "Zone: Krypty", "Crypt has its 31 presets (the game zones first)");
    for (int prog : { 0, 2, 7, 11 })
    {
        syn->setCurrentProgram (prog);
        syn->prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> audio (2, blockSize);
        float peakLevel = 0.0f;
        bool finite = true;
        for (int b = 0; b < 150; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
            if (b == 100) midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
            audio.clear();
            syn->processBlock (audio, midi);
            peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
            for (int i = 0; i < blockSize; ++i) finite &= std::isfinite (audio.getSample (0, i)) && std::isfinite (audio.getSample (1, i));
        }
        check (finite && peakLevel > 0.01f && peakLevel <= 1.0f, "Crypt '" + syn->getProgramName (prog) + "' plays (peak " + juce::String (peakLevel, 2) + ")");
        syn->releaseResources();
    }
    auto fx = loadPlugin (CRYPTFX_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (! fx->getPluginDescription().isInstrument && fx->getTotalNumInputChannels() == 2, "Crypt FX is a stereo effect");
    fx->setCurrentProgram (5);      // Broken Cartridge: 3 bits
    fx->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    float peakLevel = 0.0f;
    double ph = 0.0;
    for (int b = 0; b < 100; ++b)
    {
        for (int i = 0; i < blockSize; ++i) { const float x = 0.5f * (float) std::sin (ph); ph += 0.03; audio.setSample (0, i, x); audio.setSample (1, i, x); }
        juce::MidiBuffer midi;
        fx->processBlock (audio, midi);
        peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
    }
    check (peakLevel > 0.01f && peakLevel <= 1.0f, "Crypt FX lets the sound through, crushed (peak " + juce::String (peakLevel, 2) + ")");
    fx->releaseResources();
}


/** Negative: loads as a VST3 instrument; a MIDI note plays the photo. */
void testNegative()
{
    std::cout << "\n== Negative ==" << std::endl;
    auto fx = loadPlugin (NEGATIVE_VST3);
    if (fx == nullptr) { ++failures; return; }
    check (fx->getPluginDescription().isInstrument && fx->getTotalNumOutputChannels() == 2 && fx->acceptsMidi(), "Negative is a stereo instrument");
    fx->prepareToPlay (sampleRate, blockSize);
    juce::Thread::sleep (1500);                                  // it makes the photo's sound in the background
    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    float peakLevel = 0.0f;
    bool finite = true;
    for (int b = 0; b < 200; ++b)
    {
        audio.clear();
        midi.clear();
        if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 120), 0);
        fx->processBlock (audio, midi);
        peakLevel = juce::jmax (peakLevel, audio.getMagnitude (0, blockSize));
        for (int i = 0; i < blockSize; ++i) finite &= std::isfinite (audio.getSample (0, i));
    }
    check (finite && peakLevel > 0.01f && peakLevel <= 1.0f, "Negative: a MIDI note plays the photo (peak " + juce::String (peakLevel, 2) + ")");
    fx->releaseResources();
}


//==============================================================================
/** HOST_TORTURE=<Chord|Bend|Patt|Bass|Drum|Orbit|Micro|Hum|Phase>: the release torture test for one MIDI Cat, loaded as a real VST3.
    Note floods (all 128 notes, repeats, the same note twice, sustain, 16 channels), preset changes and project reloads while
    playing, block sizes from 1 to 4096, three sample rates, transport start / stop / jumps / tempo changes.
    Checks: no crash, valid MIDI out, no stuck notes after "all notes off" + stop, finite audio without blow-ups. */
struct TorturePlayHead : public juce::AudioPlayHead
{
    bool playing = false; double ppq = 0.0, bpm = 120.0; juce::int64 samples = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm); info.setTimeSignature (TimeSignature { 4, 4 }); info.setIsPlaying (playing);
        info.setPpqPosition (ppq); info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0); info.setTimeInSamples (samples);
        return info;
    }
};

static int runTorture (const juce::String& name)
{
    const std::map<juce::String, juce::String> paths {
        { "Chord", CHORDCAT_VST3 }, { "Bend", BENDCAT_VST3 }, { "Patt", PATTCAT_VST3 }, { "Bass", BASSCAT_VST3 }, { "Drum", DRUMCAT_VST3 },
        { "Orbit", ORBITCAT_VST3 }, { "Micro", MICROCAT_VST3 }, { "Hum", HUMCAT_VST3 }, { "Phase", PHASECAT_VST3 } };
    if (paths.count (name) == 0) { std::cout << "unknown " << name << std::endl; return 2; }
    std::cout << "\n== TORTURE " << name << "-Cat ==" << std::endl;
    juce::Random rnd (1234);

    struct Out { int badMidi = 0; bool finite = true; float peak = 0.0f; int events = 0, doubleOn = 0; std::map<int, int> held; };
    auto play = [&] (juce::AudioPluginInstance& p, TorturePlayHead& head, double sr, int blk, int ch, const juce::MidiBuffer& in, Out& o)
    {
        juce::AudioBuffer<float> audio (juce::jmax (2, ch), blk);
        audio.clear();
        juce::MidiBuffer midi (in);
        static const int traceKey = [] { auto t = juce::SystemStats::getEnvironmentVariable ("TORTURE_TRACE", {}); return t.isEmpty() ? -1 : t.upToFirstOccurrenceOf (":", false, false).getIntValue() * 128 + t.fromFirstOccurrenceOf (":", false, false).getIntValue(); }();
        if (traceKey >= 0)
            for (const auto m : in)
                if ((m.getMessage().isNoteOnOrOff() && m.getMessage().getChannel() * 128 + m.getMessage().getNoteNumber() == traceKey) || m.getMessage().isController())
                    if (m.getMessage().getChannel() == traceKey / 128)
                        std::cout << "    IN  @" << head.samples + m.samplePosition << " " << m.getMessage().getDescription() << std::endl;
        p.processBlock (audio, midi);
        if (traceKey >= 0)
            for (const auto m : midi)
                if (m.getMessage().isNoteOnOrOff() && m.getMessage().getChannel() * 128 + m.getMessage().getNoteNumber() == traceKey)
                    std::cout << "    OUT @" << head.samples + m.samplePosition << " " << m.getMessage().getDescription() << std::endl;
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            ++o.events;
            if (m.samplePosition < 0 || m.samplePosition >= blk) ++o.badMidi;
            if (msg.isNoteOn())
            {
                if (msg.getNoteNumber() < 0 || msg.getNoteNumber() > 127 || msg.getVelocity() == 0) ++o.badMidi;
                auto& h = o.held[msg.getChannel() * 128 + msg.getNoteNumber()];
                if (h > 0) ++o.doubleOn;   // the same note started again before it ended (a synth cannot tell which off belongs to which on)
                ++h;
            }
            else if (msg.isNoteOff()) { auto& h = o.held[msg.getChannel() * 128 + msg.getNoteNumber()]; h = juce::jmax (0, h - 1); }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff()) { for (auto& [k, v] : o.held) if (k / 128 == msg.getChannel()) v = 0; }
        }
        for (int c = 0; c < audio.getNumChannels(); ++c)
            for (int i = 0; i < blk; ++i) { const float x = audio.getSample (c, i); o.finite = o.finite && std::isfinite (x); o.peak = juce::jmax (o.peak, std::abs (x)); }
        head.samples += blk; head.ppq += blk / sr * head.bpm / 60.0;
    };
    auto stuck = [] (const Out& o) { int n = 0; for (auto& [k, v] : o.held) n += v; return n; };
    auto endAll = [&] (juce::AudioPluginInstance& p, TorturePlayHead& head, double sr, int blk, int ch, Out& o)
    {
        // like a DAW at the end of a song: the pedal up on every channel, then every key's note-off (one channel per block:
        // a VST3 host passes at most 2048 events in one block), then "all notes off" on every channel
        head.playing = false;
        { juce::MidiBuffer ped; for (int c = 1; c <= 16; ++c) ped.addEvent (juce::MidiMessage::controllerEvent (c, 64, 0), 0); play (p, head, sr, blk, ch, ped, o); }
        for (int c = 1; c <= 16; ++c) { juce::MidiBuffer off; for (int n = 0; n < 128; ++n) off.addEvent (juce::MidiMessage::noteOff (c, n), 0); play (p, head, sr, blk, ch, off, o); }
        { juce::MidiBuffer ano; for (int c = 1; c <= 16; ++c) ano.addEvent (juce::MidiMessage::allNotesOff (c), 0); play (p, head, sr, blk, ch, ano, o); }
        for (int b = 0; b < (int) (3.0 * sr / blk); ++b) play (p, head, sr, blk, ch, {}, o);   // 3 s for releases, tails, arps to stop
    };

    int fails = 0;
    auto report = [&] (const juce::String& scenario, const Out& o)
    {
        const int s = stuck (o);
        const bool ok = o.badMidi == 0 && s == 0 && o.finite && o.peak <= 1.0f;   // above 1.0 the DAW clips it hard
        std::cout << (ok ? "  [ok]   " : "  [FAIL] ") << scenario << ": " << o.events << " MIDI events, bad " << o.badMidi << ", stuck notes " << s
                  << ", double note-ons " << o.doubleOn << ", audio " << (o.finite ? "finite" : "NaN/inf") << " peak " << juce::String (o.peak, 2) << std::endl;
        if (s > 0) { juce::String keys; int k = 0; for (auto& [key, v] : o.held) if (v > 0 && k++ < 8) keys << "ch" << key / 128 << ":" << key % 128 << "x" << v << " "; std::cout << "         stuck: " << keys << std::endl; }
        if (! ok) ++fails;
    };

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        // 1) FLOOD: random notes on 16 channels, the same note again before its off, sustain on / off, bends, 128 notes at once
        {
            auto p = loadPlugin (paths.at (name)); if (p == nullptr) return 3;
            const int blk = 512; TorturePlayHead head; head.playing = true; p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, blk); p->prepareToPlay (sr, blk);
            const int ch = juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels());
            Out o;
            for (int b = 0; b < (int) (8.0 * sr / blk); ++b)
            {
                juce::MidiBuffer in;
                const int k = rnd.nextInt (12);
                for (int e = 0; e < k; ++e)
                {
                    const int c = 1 + rnd.nextInt (rnd.nextFloat() < 0.7f ? 1 : 16), n = 24 + rnd.nextInt (84), pos = rnd.nextInt (blk);
                    const float r = rnd.nextFloat();
                    if (r < 0.5f) in.addEvent (juce::MidiMessage::noteOn (c, n, (juce::uint8) (1 + rnd.nextInt (127))), pos);
                    else if (r < 0.9f) in.addEvent (juce::MidiMessage::noteOff (c, n), pos);
                    else if (r < 0.95f) in.addEvent (juce::MidiMessage::controllerEvent (c, 64, rnd.nextBool() ? 127 : 0), pos);
                    else in.addEvent (juce::MidiMessage::pitchWheel (c, rnd.nextInt (16384)), pos);
                }
                if (b % 400 == 200) for (int n = 0; n < 128; ++n) in.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);   // every key at once
                if (b % 400 == 210) for (int n = 0; n < 128; ++n) in.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                play (*p, head, sr, blk, ch, in, o);
            }
            endAll (*p, head, sr, blk, ch, o);
            report ("FLOOD @" + juce::String ((int) sr), o);
            p->setPlayHead (nullptr);
        }
        // 2) PRESETS: a new preset every 25 blocks and the whole project saved + loaded every 60 blocks - while notes are held
        {
            auto p = loadPlugin (paths.at (name)); if (p == nullptr) return 3;
            const int blk = 256; TorturePlayHead head; head.playing = true; p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, blk); p->prepareToPlay (sr, blk);
            const int ch = juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels());
            Out o;
            const int progs = juce::jmax (1, p->getNumPrograms());
            for (int b = 0; b < (int) (8.0 * sr / blk); ++b)
            {
                juce::MidiBuffer in;
                if (b % 10 == 0) in.addEvent (juce::MidiMessage::noteOn (1, 48 + rnd.nextInt (24), (juce::uint8) 100), rnd.nextInt (blk));
                if (b % 10 == 7) in.addEvent (juce::MidiMessage::noteOff (1, 48 + rnd.nextInt (24)), rnd.nextInt (blk));
                if (b % 25 == 0) p->setCurrentProgram (rnd.nextInt (progs));
                if (b % 60 == 30) { juce::MemoryBlock mb; p->getStateInformation (mb); p->setStateInformation (mb.getData(), (int) mb.getSize()); }
                play (*p, head, sr, blk, ch, in, o);
            }
            // close the notes we opened (we do not track which ones the plug-in still holds: endAll sends every off)
            endAll (*p, head, sr, blk, ch, o);
            report ("PRESETS + RELOAD @" + juce::String ((int) sr), o);
            p->setPlayHead (nullptr);
        }
        // 3) BLOCKS + TRANSPORT: every block a different size (1 .. 4096), play / stop, jumps back, tempo 60 .. 200
        {
            auto p = loadPlugin (paths.at (name)); if (p == nullptr) return 3;
            const int maxBlk = 4096; TorturePlayHead head; head.playing = true; p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, maxBlk); p->prepareToPlay (sr, maxBlk);
            const int ch = juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels());
            Out o;
            double t = 0.0;
            while (t < 8.0)
            {
                const int blk = rnd.nextFloat() < 0.2f ? 1 + rnd.nextInt (8) : 1 + rnd.nextInt (maxBlk);
                juce::MidiBuffer in;
                if (rnd.nextFloat() < 0.15f) in.addEvent (juce::MidiMessage::noteOn (1, 48 + rnd.nextInt (24), (juce::uint8) 100), rnd.nextInt (blk));
                if (rnd.nextFloat() < 0.12f) in.addEvent (juce::MidiMessage::noteOff (1, 48 + rnd.nextInt (24)), rnd.nextInt (blk));
                if (rnd.nextFloat() < 0.02f) head.playing = ! head.playing;
                if (rnd.nextFloat() < 0.01f) head.ppq = juce::jmax (0.0, head.ppq - rnd.nextFloat() * 16.0);
                if (rnd.nextFloat() < 0.01f) head.bpm = 60.0 + rnd.nextFloat() * 140.0;
                play (*p, head, sr, blk, ch, in, o);
                t += blk / sr;
            }
            endAll (*p, head, sr, 512, ch, o);
            report ("BLOCKS 1-4096 + TRANSPORT @" + juce::String ((int) sr), o);
            p->setPlayHead (nullptr);
        }
    }
    std::cout << (fails == 0 ? "TORTURE PASSED" : juce::String (fails) + " TORTURE FAILURES") << std::endl;
    return fails == 0 ? 0 : 1;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    if (auto t = juce::SystemStats::getEnvironmentVariable ("HOST_TORTURE", {}); t.isNotEmpty()) return runTorture (t);

    // HOST_ONLY=Master (or Fat, Pinball...): just that one test, for hunting a single plug-in's problem
    if (auto only = juce::SystemStats::getEnvironmentVariable ("HOST_ONLY", {}); only.isNotEmpty())
    {
        if (only == "Master") testMasterCat();
        else if (only == "Fat") testFatCat();
        else if (only == "Pinball") testPinballCat();
        else if (only == "Chop") testChopCat();
        else if (only == "Hero") testHeroCat();
        std::cout << "\n" << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
        return failures == 0 ? 0 : 1;
    }

    testChordCatStandalone (CHORDCAT_VST3);
    testChain (CHORDCAT_VST3, PATTCAT_VST3, BENDCAT_VST3);
    testRegressions (CHORDCAT_VST3, PATTCAT_VST3, BENDCAT_VST3);
    testPattCatBounce (PATTCAT_VST3);
    testDrumCat (DRUMCAT_VST3);
    testOrbitCat (ORBITCAT_VST3);
    testSingCat (SINGCAT_VST3);
    testPresetPrograms();
    testCatLink();
    testBassCat();
    testChordCatStrum();
    testGlideCat();
    testTalkCatSinger();
    testLifeCat();
    testCatLink2();
    testEchoCat();
    testMicroCat();
   #ifndef CAT_NO_RETIRED
    testHumCat();
   #endif
    testGlitchCat();
    testMolten();
    testSwarm();
    testNegative();
    testVortex();
    testCrypt();
   #ifndef CAT_NO_RETIRED
    testPolyBoard();
   #endif
    testGateCat();
   #ifndef CAT_NO_RETIRED
    testHaloCat();
   #endif
   #ifndef CAT_NO_RETIRED
    testHeroCat();
   #endif
    testChopCat();
    testMasterCat();
   #ifndef CAT_NO_RETIRED
    testPinballCat();
   #endif
    testFatCat();

    std::cout << "\n" << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
