#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

namespace
{
AudioParameterFloatAttributes percent()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
}
AudioParameterFloatAttributes seconds()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s"; });
}
}

AudioProcessorValueTreeState::ParameterLayout SynesthesiaProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    // the picture
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Style", canvas::styleNames(), 0));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "shape", 1 }, "Shape", 0, 999, 7));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "palette", 1 }, "Colours", canvas::paletteNames(), 0));
    for (auto [id, name, def] : { std::tuple { "warp", "Warp", 0.5f }, { "detail", "Detail", 0.5f } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "light", 1 }, "Light", NormalisableRange<float> (0.3f, 1.6f), 1.0f, percent()));
    // the scan line: where it reads, how it wanders, how fast the picture moves
    for (auto [id, name, def] : { std::tuple { "scan", "Scan", 0.5f }, { "drift", "Drift", 0.25f }, { "motion", "Motion", 0.2f } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent()));
    // the sound
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "chord", 1 }, "Mood chord", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone", NormalisableRange<float> (0.0f, 1.0f), 0.6f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", NormalisableRange<float> (0.002f, 4.0f, 0.0f, 0.3f), 0.02f, seconds()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (0.02f, 8.0f, 0.0f, 0.35f), 0.8f, seconds()));
    for (auto [id, name, def] : { std::tuple { "glide", "Glide", 0.0f }, { "width", "Width", 0.5f }, { "space", "Space", 0.3f }, { "react", "React", 0.5f } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<SynesthesiaProcessor::Preset>& SynesthesiaProcessor::presets()
{
    // style: 0 Chrome 1 Ring 2 Glow 3 Marble 4 Dunes 5 Grooves 6 Glass 7 Waves
    // palette: 0 style colours, 1 Ocean 2 Teal 3 Graphite 4 Sunset 5 Ember 6 Sand 7 Acid 8 Violet
    static const std::vector<Preset> list {
        { "Liquid Chrome Lead",  {} },
        { "Glowing Horizon",     { { "style", 2 }, { "shape", 12 }, { "tone", 0.45f }, { "attack", 0.4f }, { "release", 2.5f }, { "space", 0.55f }, { "chord", 1 }, { "motion", 0.25f } } },
        { "Marble Choir",        { { "style", 3 }, { "shape", 11 }, { "chord", 1 }, { "attack", 0.9f }, { "release", 3.5f }, { "space", 0.6f }, { "drift", 0.4f }, { "tone", 0.5f } } },
        { "Desert Dunes Pad",    { { "style", 4 }, { "shape", 9 }, { "palette", 6 }, { "chord", 1 }, { "attack", 1.5f }, { "release", 4.0f }, { "space", 0.65f }, { "motion", 0.35f }, { "tone", 0.4f } } },
        { "Vinyl Grooves Bass",  { { "style", 5 }, { "shape", 3 }, { "tone", 0.35f }, { "attack", 0.004f }, { "release", 0.25f }, { "space", 0.1f }, { "width", 0.2f }, { "drift", 0.0f }, { "glide", 0.25f } } },
        { "Acid Glass",          { { "style", 6 }, { "shape", 14 }, { "palette", 7 }, { "tone", 0.75f }, { "detail", 0.8f }, { "drift", 0.6f }, { "motion", 0.5f } } },
        { "Velvet Waves",        { { "style", 7 }, { "shape", 4 }, { "palette", 8 }, { "chord", 1 }, { "attack", 0.6f }, { "release", 3.0f }, { "space", 0.5f }, { "tone", 0.5f } } },
        { "Chrome Ring Bells",   { { "style", 1 }, { "shape", 3 }, { "tone", 0.8f }, { "attack", 0.003f }, { "release", 2.0f }, { "space", 0.45f }, { "detail", 0.7f } } },
        { "Sunset Strings",      { { "style", 0 }, { "shape", 21 }, { "palette", 4 }, { "chord", 1 }, { "attack", 0.5f }, { "release", 2.0f }, { "space", 0.45f }, { "warp", 0.7f } } },
        { "Graphite Machine",    { { "style", 5 }, { "shape", 40 }, { "palette", 3 }, { "tone", 0.55f }, { "drift", 0.8f }, { "motion", 0.6f }, { "attack", 0.01f }, { "release", 0.4f } } },
        { "Living Painting",     { { "style", 7 }, { "shape", 77 }, { "palette", 1 }, { "drift", 0.7f }, { "motion", 0.8f }, { "react", 0.9f }, { "chord", 1 }, { "release", 2.5f }, { "space", 0.5f } } },
    };
    return list;
}

void SynesthesiaProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String SynesthesiaProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

SynesthesiaProcessor::SynesthesiaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      Thread ("Synesthesia painter"),
      apvts (*this, nullptr, "Synesthesia", createLayout())
{
    applyPreset (0);
    startThread (Thread::Priority::low);
}

SynesthesiaProcessor::~SynesthesiaProcessor() { stopThread (2000); }

bool SynesthesiaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void SynesthesiaProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
}

canvas::Settings SynesthesiaProcessor::settings() const
{
    canvas::Settings s;
    s.tone = p ("tone"); s.attack = p ("attack"); s.release = p ("release"); s.space = p ("space"); s.outDb = p ("output");
    s.glide = p ("glide"); s.width = p ("width"); s.chord = p ("chord") > 0.5f;
    s.mood.chord = moodChord.load(); s.mood.bright = moodBright.load(); s.mood.colourful = moodColourful.load();
    return s;
}

void SynesthesiaProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    buffer.clear();
    const auto s = settings();
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = jlimit (0, buffer.getNumSamples(), meta.samplePosition);
        if (at > pos) { engine.process (buffer, pos, at - pos, s); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber(), m.getFloatVelocity(), s);
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allOff();
    }
    if (pos < buffer.getNumSamples()) engine.process (buffer, pos, buffer.getNumSamples() - pos, s);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

//==============================================================================
// The painter: 30 times a second it looks at the picture and, when something changed, paints the scan line
// into a new wave (and the screen, when it is open).
void SynesthesiaProcessor::run()
{
    float time = 0, wander = 0, breath = 0;
    double lastSr = 0;
    std::vector<canvas::Rgb> row, img;
    canvas::Look last; last.style = -1;
    float lastScan = -1;
    int lastPaintedVersion = -1, paintedLookHash = 0, frame = 0, sharpW = 0, stillFrames = 0;
    auto lookHash = [] (const canvas::Look& L) {
        int64 h = L.style * 7919 + L.shape * 104729;
        for (float f : { L.warp, L.detail, L.light, L.time }) h = h * 31 + roundToInt (f * 10000.0f);
        for (auto& c : L.c) h = h * 31 + roundToInt ((c.r + c.g * 3 + c.b * 7) * 1000.0f);
        return (int) (h ^ (h >> 32));
    };

    while (! threadShouldExit())
    {
        const double sr = engine.getSampleRate();
        const float dt = 1.0f / 30.0f;
        // REACT: the picture breathes with the sound - louder = brighter and it moves faster
        const float lvl = jmin (1.0f, engine.level.load() * 4.0f), react = p ("react");
        breath += (lvl * react - breath) * 0.25f;
        pulse.store (breath);
        time += dt * (p ("motion") * p ("motion") * 1.6f + breath * 0.8f);
        wander += dt * (0.15f + p ("drift") * 0.6f);

        canvas::Look L;
        L.style = roundToInt (p ("style")); L.shape = roundToInt (p ("shape"));
        L.warp = p ("warp"); L.detail = p ("detail"); L.light = p ("light");   // (the breathing glow is drawn on top by the screen, so a still picture stays sharp) L.time = time;
        { const SpinLock::ScopedLockType sl (customLock); L.c = canvas::paletteColours (roundToInt (p ("palette")), L.style, custom); }
        const auto mood = canvas::moodOf (L.c);
        moodChord.store (mood.chord); moodBright.store (mood.bright); moodColourful.store (mood.colourful);

        // DRIFT: the scan line wanders slowly up and down around SCAN
        const float drift = p ("drift");
        const float scanY = jlimit (0.02f, 0.98f, p ("scan") + drift * 0.38f * std::sin (wander) + drift * 0.08f * std::sin (wander * 2.7f + 1.0f));
        scanNow.store (scanY);

        const int h = lookHash (L);
        const bool lookChanged = h != lookHash (last), scanMoved = std::abs (scanY - lastScan) > 0.0005f;
        if (lookChanged || scanMoved || sr != lastSr)
        {
            canvas::renderRow (L, scanY, 512, row);
            maker.make (row, engine.tableToFill(), sr);
            engine.publish();
            last = L; lastScan = scanY; lastSr = sr;
        }

        // the screen: while the picture changes, a quick version (half the monitor's pixels, 15 times a second);
        // as soon as it stands still, once more at the full sharpness of the monitor (4K too)
        if (editorOpen.load())
        {
            const int fullW = jlimit (480, 3200, wantWidth.load()), quickW = jlimit (480, 1200, fullW / 2);
            auto publishPicture = [&] (const std::vector<canvas::Rgb>& src, int w)
            {
                const SpinLock::ScopedLockType sl (pictureLock);
                picture.w = w; picture.h = roundToInt ((float) w * 210.0f / 480.0f);
                picture.rgb = src; picture.row = row; picture.scanY = scanY;
                lastPaintedVersion = ++pictureVersion;
            };
            if (h != paintedLookHash || lastPaintedVersion < 0)
            {
                if ((++frame % 2) == 0 || lastPaintedVersion < 0)
                {
                    paintParallel (L, quickW, roundToInt ((float) quickW * 210.0f / 480.0f), img);
                    paintedLookHash = h; sharpW = quickW; stillFrames = 0;
                    publishPicture (img, quickW);
                }
            }
            else if (sharpW < fullW && ++stillFrames >= 6)   // still for 0.2 s: paint it sharp
            {
                paintParallel (L, fullW, roundToInt ((float) fullW * 210.0f / 480.0f), img);
                sharpW = fullW;
                publishPicture (img, fullW);
            }
        }
        if (! editorOpen.load()) lastPaintedVersion = -1;   // when it opens again, paint at once
        wait (33);
    }
}

// one picture, painted by several threads at once (each paints a band of rows)
void SynesthesiaProcessor::paintParallel (const canvas::Look& L, int w, int h, std::vector<canvas::Rgb>& out)
{
    out.resize ((size_t) (w * h));
    const int bands = jmax (1, pool.getNumThreads() * 3), step = (h + bands - 1) / bands;
    std::atomic<int> left { 0 };
    for (int y0 = 0; y0 < h; y0 += step)
    {
        const int y1 = jmin (h, y0 + step);
        ++left;
        pool.addJob (std::function<void()> ([&L, w, h, y0, y1, &out, &left]
        {
            canvas::renderRows (L, w, h, y0, y1, out.data());
            --left;
        }));
    }
    while (left.load() > 0 && ! threadShouldExit()) Thread::sleep (1);
    while (left.load() > 0) Thread::sleep (1);   // never leave while a helper still paints into out
}

void SynesthesiaProcessor::copyPicture (Picture& out)
{
    const SpinLock::ScopedLockType sl (pictureLock);
    out = picture;
}

void SynesthesiaProcessor::setCustomColours (const std::array<canvas::Rgb, 5>& c)
{
    { const SpinLock::ScopedLockType sl (customLock); custom = c; }
    if (auto* prm = apvts.getParameter ("palette")) prm->setValueNotifyingHost (prm->convertTo0to1 (9.0f));
}

void SynesthesiaProcessor::surprise()
{
    auto set = [this] (const char* id, float v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    set ("style", (float) random.nextInt (8));
    set ("shape", (float) random.nextInt (1000));
    set ("warp", 0.2f + random.nextFloat() * 0.65f);
    set ("detail", 0.2f + random.nextFloat() * 0.65f);
    if (random.nextFloat() < 0.5f) setCustomColours (canvas::randomPalette (random));
    else set ("palette", (float) random.nextInt (9));
    currentPreset = -1;
}

//==============================================================================
void SynesthesiaProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    String cols;
    { const SpinLock::ScopedLockType sl (customLock); for (auto& c : custom) cols << Colour::fromFloatRGBA (c.r, c.g, c.b, 1.0f).toDisplayString (false) << " "; }
    state.setProperty ("custom", cols.trim(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void SynesthesiaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        const auto cols = StringArray::fromTokens (state.getProperty ("custom", "").toString(), " ", "");
        if (cols.size() == 5)
        {
            const SpinLock::ScopedLockType sl (customLock);
            for (int i = 0; i < 5; ++i)
            {
                const auto c = Colour::fromString ("ff" + cols[i]);
                custom[(size_t) i] = { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() };
            }
        }
        state.removeProperty ("preset", nullptr);
        state.removeProperty ("custom", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* SynesthesiaProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<SynesthesiaEditor> (*this), "Synesthesia");
}

#ifndef CAT_AS_GUEST
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<SynesthesiaProcessor>();
}
#endif
