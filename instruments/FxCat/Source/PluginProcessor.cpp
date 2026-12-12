#include "ProEditor.h"
#include "PluginProcessor.h"
#include "BendRange.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout FxCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    cat::addBendRange (layout);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "gen", 1 }, "Generator", fx::generatorChoices(), 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Tempo Sync", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "bars", 1 }, "Bars", StringArray { "1 bar", "2 bars", "4 bars", "8 bars" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v > 0.995f ? String ("open") : String (roundToInt (v * 100)) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (-30.0f, 6.0f), -6.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    return layout;
}

//==============================================================================
const std::vector<FxCatProcessor::Kit>& FxCatProcessor::kits()
{
    using namespace fx;
    static const std::vector<Kit> list {
        { "Anything Goes",   "MIX",         { Riser, Laser, Meow, Impact, Wind, Coin, Whoosh, Metal, Purr, Explosion, Space, Impossible } },
        { "Transitions",     "TRANSITIONS", { Riser, Riser, Downlifter, Downlifter, Whoosh, Whoosh, Impact, Impact, Sweep, Sweep, Riser, Impact } },
        { "Cinematic",       "TRANSITIONS", { Impact, Riser, Downlifter, Whoosh, Drone, Metal, Explosion, Sweep, Impact, Wind, Riser, Space } },
        { "8-Bit Game",      "GAME",        { Laser, Laser, Coin, Coin, Explosion, PowerUp, PowerUp, Jump, Jump, Beeps, Glitch, Explosion } },
        { "Arcade Battle",   "GAME",        { Laser, Explosion, Laser, Impact, Glitch, PowerUp, Explosion, Laser, Jump, Coin, Glitch, Beeps } },
        { "Atmospheres",     "ATMOSPHERE",  { Wind, Wind, Drone, Drone, Metal, Metal, Space, Space, Wind, Drone, Space, Metal } },
        { "Sci-Fi Lab",      "ATMOSPHERE",  { Space, Beeps, Laser, Metal, Glitch, Space, Beeps, Drone, Glitch, Laser, Metal, Impossible } },
        { "Cat Choir",       "CAT",         { Meow, Meow, Meow, Meow, Meow, Meow, Purr, Purr, Purr, Hiss, Hiss, Hiss } },
        { "Angry Cats",      "CAT",         { Hiss, Meow, Hiss, Meow, Glitch, Hiss, Meow, Impact, Hiss, Meow, Purr, Hiss } },
        { "Impossible",      "IMPOSSIBLE",  { Impossible, Impossible, Impossible, Impossible, Impossible, Impossible, Impossible, Impossible, Impossible, Impossible, Impossible, Impossible } },
    };
    return list;
}

int FxCatProcessor::getNumPrograms() { return (int) kits().size(); }
const String FxCatProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (kits()[(size_t) i].name) : String(); }

void FxCatProcessor::applyKit (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    const auto& k = kits()[(size_t) index];
    for (int i = 0; i < numSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        s.recipe = fx::Recipe();
        s.recipe.kind = k.kinds[(size_t) i];
        s.recipe.seed = 1000 * (index + 1) + 37 * i + 5;
        s.locked = false;
        s.dirty = true;
    }
    currentKit = index;
    timerCallback();
}

//==============================================================================
FxCatProcessor::FxCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& p : playing) p = 0.0f;
    applyKit (0);
    startTimerHz (10);
}

FxCatProcessor::~FxCatProcessor() { stopTimer(); }

bool FxCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled()) return false;
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

void FxCatProcessor::renderSlot (int i)
{
    auto& s = slots[(size_t) i];
    auto r = s.recipe;
    r.sync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    r.bars = 1 << roundToInt (apvts.getRawParameterValue ("bars")->load());
    auto buf = std::make_shared<AudioBuffer<float>> (fx::render (r, sampleRateNow.load(), tempo(), s.user.get(), s.userRate));
    // the picture: 200 peaks
    s.peaks.assign (200, 0.0f);
    const int n = buf->getNumSamples();
    for (int p = 0; p < 200; ++p)
    {
        const int a = n * p / 200, b = jmax (a + 1, n * (p + 1) / 200);
        s.peaks[(size_t) p] = jmax (buf->getMagnitude (0, a, jmin (b, n) - a), buf->getMagnitude (1, a, jmin (b, n) - a));
    }
    {
        const SpinLock::ScopedLockType sl (soundLock);
        if (s.sound) graveyard.push_back (s.sound);
        s.sound = buf;
    }
    s.dirty = false;
    ++version;
}

void FxCatProcessor::timerCallback()
{
    // the tempo or the sync settings moved: transitions follow
    const bool sync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    const int bars = roundToInt (apvts.getRawParameterValue ("bars")->load());
    if (sync != renderedSync || bars != renderedBars || (sync && std::abs (tempo() - renderedBpm) > 0.5))
    {
        for (auto& s : slots) if (fx::isTransition (s.recipe.kind)) s.dirty = true;
        renderedSync = sync; renderedBars = bars; renderedBpm = tempo();
    }
    if (std::abs (sampleRateNow.load() - renderedRate) > 1.0) { for (auto& s : slots) s.dirty = true; renderedRate = sampleRateNow.load(); }
    for (int i = 0; i < numSlots; ++i) if (slots[(size_t) i].dirty) renderSlot (i);
    // free old sounds no voice is playing any more
    std::vector<std::shared_ptr<AudioBuffer<float>>> keep;
    {
        const SpinLock::ScopedLockType sl (soundLock);
        for (auto& g : graveyard) if (g.use_count() > 1) keep.push_back (g);
        graveyard.swap (keep);
    }
}

void FxCatProcessor::generate (int i)
{
    auto& s = slot (i);
    if (s.locked) return;
    const int menu = roundToInt (apvts.getRawParameterValue ("gen")->load());
    const auto keepTweaks = s.recipe;
    s.recipe = fx::Recipe();
    s.recipe.kind = fx::pickKind (menu, random);
    s.recipe.seed = random.nextInt64() & 0x7fffffffffffLL;
    s.recipe.pitch = keepTweaks.pitch; s.recipe.grit = keepTweaks.grit;   // your sliders stay where they were
    if (keepTweaks.realSource == fx::numReal && s.user != nullptr)            // and your own sample stays in
    { s.recipe.realSource = fx::numReal; s.recipe.userSample = keepTweaks.userSample; s.recipe.realMix = keepTweaks.realMix; }
    s.dirty = true;
    currentKit = -1;
    renderSlot (i);
}

void FxCatProcessor::generateAll()
{
    for (int i = 0; i < numSlots; ++i) generate (i);
}

bool FxCatProcessor::loadUserSample (int i, const File& f)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples < 64) return false;
    const int len = (int) jmin<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 30.0));   // up to 30 s
    auto buf = std::make_shared<AudioBuffer<float>> ((int) jmin (2u, reader->numChannels), len);
    reader->read (buf.get(), 0, len, 0, true, buf->getNumChannels() > 1);
    auto& s = slot (i);
    s.user = buf; s.userRate = reader->sampleRate;
    s.recipe.userSample = f.getFullPathName();
    s.recipe.realSource = fx::numReal;
    if (s.recipe.realMix < 0.0f) s.recipe.realMix = 0.7f;
    changed (i);
    return true;
}

void FxCatProcessor::changed (int i) { slot (i).dirty = true; currentKit = -1; }

File FxCatProcessor::writeWav (int i, File target)
{
    renderSlot (jlimit (0, numSlots - 1, i));
    auto& s = slot (i);
    if (target == File())
        target = File::getSpecialLocation (File::tempDirectory).getChildFile ("FX-Cat")
                     .getChildFile ("FX-Cat " + s.recipe.name() + " " + String (s.recipe.seed % 10000) + ".wav");
    target.getParentDirectory().createDirectory();
    target.deleteFile();
    std::shared_ptr<AudioBuffer<float>> buf;
    { const SpinLock::ScopedLockType sl (soundLock); buf = s.sound; }
    if (buf == nullptr) return {};
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (target.createOutputStream().release());
    if (os == nullptr) return {};
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), sampleRateNow.load(), 2, 24, {}, 0));
    if (w == nullptr) return {};
    os.release();
    w->writeFromAudioSampleBuffer (*buf, 0, buf->getNumSamples());
    return target;
}

//==============================================================================
void FxCatProcessor::prepareToPlay (double sampleRate, int)
{
    limiter.prepare (sampleRate);
    sampleRateNow = sampleRate;
    for (auto& v : voices) v = Voice();
}

void FxCatProcessor::startVoice (int slotIndex, int note, double rate, float gain)
{
    std::shared_ptr<AudioBuffer<float>> snd;
    {
        const SpinLock::ScopedTryLockType sl (soundLock);
        if (! sl.isLocked()) return;
        snd = slots[(size_t) slotIndex].sound;
    }
    if (snd == nullptr) return;
    Voice* v = nullptr;
    for (auto& x : voices) if (x.sound == nullptr) { v = &x; break; }
    if (v == nullptr)   // the one furthest along gives way
    {
        v = &voices[0];
        for (auto& x : voices) if (x.pos / jmax (1, x.sound->getNumSamples()) > v->pos / jmax (1, v->sound->getNumSamples())) v = &x;
    }
    v->sound = snd; v->slot = slotIndex; v->note = note; v->pos = 0; v->rate = rate; v->gain = gain; v->fade = 1; v->fadeStep = 0;
}

void FxCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    modWheel.process (midi);
    mergeComputerKeyboard (midi, buffer.getNumSamples());
    midiLearn.processMidi (midi);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = *b;

    const int n = buffer.getNumSamples();
    buffer.clear();
    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const float bendRange = cat::bendRangeSemis (apvts);

    if (const int a = auditionRequest.exchange (-1); a >= 0) startVoice (a, -1, 1.0, 0.8f);

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        const double bendMul = std::pow (2.0, bend / 12.0);
        for (auto& v : voices)
        {
            if (v.sound == nullptr) continue;
            const int len = v.sound->getNumSamples();
            const float* sl = v.sound->getReadPointer (0); const float* sr2 = v.sound->getReadPointer (1);
            const double step = v.rate * bendMul * (v.sound ? 1.0 : 1.0);
            for (int i = pos; i < end; ++i)
            {
                const int i0 = (int) v.pos;
                if (i0 + 1 >= len || v.fade <= 0.0f) { v.sound = nullptr; break; }
                const float fr = (float) (v.pos - i0);
                const float g = v.gain * v.fade;
                L[i] += (sl[i0] + (sl[i0 + 1] - sl[i0]) * fr) * g;
                if (R) R[i] += (sr2[i0] + (sr2[i0 + 1] - sr2[i0]) * fr) * g;
                v.pos += step;
                v.fade -= v.fadeStep;
            }
        }
        pos = end;
    };
    for (const auto meta : midi)
    {
        renderTo (jlimit (0, n, meta.samplePosition));
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int note = m.getNoteNumber();
            const int octave = note / 12 - 5;                    // C4 (60) plays the sound as made
            startVoice (note % 12, note, std::pow (2.0, (double) octave), 0.25f + 0.75f * m.getFloatVelocity());
        }
        else if (m.isNoteOff())
        {
            // one-shots: short sounds play to the end, long ones (drones, wind) fade out when you let go
            for (auto& v : voices)
                if (v.sound && v.note == m.getNoteNumber() && v.fadeStep == 0.0f)
                    if ((double) v.sound->getNumSamples() / v.rate > 3.0 * sr) v.fadeStep = (float) (1.0 / (0.8 * sr));
        }
        else if (m.isPitchWheel()) bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * bendRange;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) if (v.sound) v.fadeStep = (float) (1.0 / (0.05 * sr));
    }
    renderTo (n);

    // the master: tone (a low-pass the mod wheel closes) and volume
    const float tone = apvts.getRawParameterValue ("tone")->load();
    if (tone < 0.995f)
    {
        const float cut = 150.0f * std::pow (2.0f, tone * 7.0f);
        const float g = std::tan (MathConstants<float>::pi * jmin (cut, (float) sr * 0.45f) / (float) sr), k = 1.2f;
        for (int ch = 0; ch < jmin (2, buffer.getNumChannels()); ++ch)
        {
            float* x = buffer.getWritePointer (ch); float& s1 = toneState[ch][0]; float& s2 = toneState[ch][1];
            for (int i = 0; i < n; ++i)
            {
                const float a1 = 1.0f / (1.0f + g * (g + k)), v3 = x[i] - s2, v1 = a1 * s1 + g * a1 * v3, v2 = s2 + g * v1;
                s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; x[i] = v2;
            }
        }
    }
    const float target = Decibels::decibelsToGain (apvts.getRawParameterValue ("volume")->load());
    for (int i = 0; i < n; ++i)
    {
        levelSmoothed += (target - levelSmoothed) * 0.002f;
        L[i] *= levelSmoothed; if (R) R[i] *= levelSmoothed;
    }
    if (R) limiter.process (L, R, n);

    for (int s = 0; s < numSlots; ++s)
    {
        float lv = 0;
        for (auto& v : voices) if (v.sound && v.slot == s) lv = 1.0f;
        playing[(size_t) s] = lv;
    }
}

//==============================================================================
void FxCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("FXCAT");
    root.setProperty ("kit", currentKit.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    ValueTree sl ("SLOTS");
    for (auto& s : slots) { auto t = s.recipe.toTree(); t.setProperty ("locked", s.locked, nullptr); sl.appendChild (t, nullptr); }
    root.appendChild (sl, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void FxCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("FXCAT")) return;
    currentKit = (int) root.getProperty ("kit", -1);
    const auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    const auto learn = root.getChildWithName (cat::MidiLearnManager::treeId);
    if (learn.isValid()) midiLearn.fromValueTree (learn);
    const auto sl = root.getChildWithName ("SLOTS");
    for (int i = 0; i < jmin (numSlots, sl.getNumChildren()); ++i)
    {
        slots[(size_t) i].recipe = fx::Recipe::fromTree (sl.getChild (i));
        slots[(size_t) i].locked = (bool) sl.getChild (i).getProperty ("locked", false);
        slots[(size_t) i].user.reset();
        if (slots[(size_t) i].recipe.userSample.isNotEmpty())
        {
            const auto keep = slots[(size_t) i].recipe;
            if (! loadUserSample (i, File (keep.userSample))) slots[(size_t) i].recipe.realSource = -1;   // the file moved: back to the built-in sound
            else slots[(size_t) i].recipe = keep;
        }
        slots[(size_t) i].dirty = true;
    }
    if (MessageManager::getInstanceWithoutCreating() != nullptr && MessageManager::getInstance()->isThisTheMessageThread()) timerCallback();
}

AudioProcessorEditor* FxCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<FxCatEditor> (*this), "FX-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<FxCatProcessor>();
}
