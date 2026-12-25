#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>

/*  Aftertouch for every Cat instrument (MicroFreak, Keystep, any keyboard that sends pressure).

    Pressing harder on a held key sends "pressure". Two kinds exist:
      - channel pressure: one value for the whole keyboard
      - poly aftertouch: a value for every key (the MicroFreak can send this)
    Both are read here. The strongest pressure of the held keys drives one target you pick in the footer of the Cat:
      Bright  - the sound opens (a high shelf, up to +10 dB)
      Vibrato - the pitch shivers (a tiny moving delay, like a tape wobble, about +-25 cents)
      Swell   - the held note gets louder (up to +6 dB)
      Mod     - becomes the mod wheel (CC 1), for Cats that already use the wheel
    It works around the Cat's own sound engine, so every instrument gets it without changing its engine. */
namespace cat
{
struct Aftertouch
{
    enum Dest { Off, Bright, Vibrato, Swell, Mod };
    static juce::StringArray destNames() { return { "Off", "Bright", "Vibrato", "Swell", "Mod wheel" }; }

    std::atomic<int> dest { Bright };
    std::atomic<float> amount { 0.75f };
    std::atomic<float> pressureNow { 0.0f };   // for the little meter in the footer
};

/** Anything that offers aftertouch (the footer looks for this). */
class AftertouchHost
{
public:
    virtual ~AftertouchHost() = default;
    virtual Aftertouch& aftertouch() = 0;
};

/** Wraps a Cat instrument: reads pressure from the MIDI, shapes the sound after the engine. */
template <class P>
class WithAftertouch : public P, public AftertouchHost
{
public:
    WithAftertouch()
    {
        // Cats that already use pressure themselves start with this off (it would double)
        const juce::String n = P::getName();
        if (n.startsWith ("Fat-Cat") || n.startsWith ("Prism-Cat")) at.dest = Aftertouch::Off;
    }

    Aftertouch& aftertouch() override { return at; }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override
    {
        sr = sampleRate;
        delay.assign (2, std::vector<float> ((size_t) (sampleRate * 0.03) + 4, 0.0f));
        writePos = 0; lfo = 0; smooth = 0;
        for (auto& f : shelf) f.reset();
        P::prepareToPlay (sampleRate, samplesPerBlock);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        // 1. read the pressure (channel pressure, poly aftertouch per key; a released key lets go of its pressure)
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isChannelPressure()) channel = (float) m.getChannelPressureValue() / 127.0f;
            else if (m.isAftertouch()) poly[(size_t) m.getNoteNumber()] = (float) m.getAfterTouchValue() / 127.0f;
            else if (m.isNoteOff() || (m.isNoteOn() && m.getVelocity() == 0)) poly[(size_t) m.getNoteNumber()] = 0.0f;
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { channel = 0; poly.fill (0.0f); }
        }
        float target = channel;
        for (float v : poly) target = juce::jmax (target, v);

        const int dest = at.dest.load();
        const float amt = at.amount.load();

        // Mod: pressure becomes the mod wheel, sent into the Cat with the other MIDI
        if (dest == Aftertouch::Mod)
        {
            const int cc = juce::roundToInt (target * amt * 127.0f);
            if (cc != lastCc) { midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, cc), 0); lastCc = cc; }
        }
        else lastCc = -1;

        P::processBlock (buffer, midi);

        // 2. shape the sound with it (smoothly, so nothing clicks)
        const int n = buffer.getNumSamples(), chans = juce::jmin (2, buffer.getNumChannels());
        const float k = 1.0f - std::exp (-1.0f / (0.012f * (float) sr));   // ~12 ms glide
        float startSmooth = smooth;
        if (dest == Aftertouch::Bright)
        {
            for (int i = 0; i < n; ++i) smooth += (target - smooth) * k;
            const float db = 10.0f * amt * smooth;
            if (std::abs (db - lastDb) > 0.05f || dest != lastDest)
            {
                const auto c = juce::IIRCoefficients::makeHighShelf (sr, 2500.0, 0.7, juce::Decibels::decibelsToGain (db));
                for (auto& f : shelf) f.setCoefficients (c);
                lastDb = db;
            }
            if (db > 0.05f) for (int ch = 0; ch < chans; ++ch) shelf[(size_t) ch].processSamples (buffer.getWritePointer (ch), n);
        }
        else if (dest == Aftertouch::Swell)
        {
            for (int i = 0; i < n; ++i)
            {
                smooth += (target - smooth) * k;
                const float g = juce::Decibels::decibelsToGain (6.0f * amt * smooth);
                for (int ch = 0; ch < chans; ++ch) buffer.getWritePointer (ch)[i] *= g;
            }
        }
        else if (dest == Aftertouch::Vibrato && ! delay.empty())
        {
            const int len = (int) delay[0].size();
            const float base = 0.004f * (float) sr, depth = 0.0004f * (float) sr;   // 4 ms +- 0.4 ms at 5.5 Hz = about +-25 cents
            const float step = 5.5f / (float) sr;
            for (int i = 0; i < n; ++i)
            {
                smooth += (target - smooth) * k;
                lfo += step; if (lfo >= 1.0f) lfo -= 1.0f;
                const float d = base + depth * amt * smooth * std::sin (juce::MathConstants<float>::twoPi * lfo);
                float rp = (float) writePos - d; if (rp < 0) rp += (float) len;
                const int i0 = (int) rp, i1 = (i0 + 1) % len; const float fr = rp - (float) i0;
                for (int ch = 0; ch < chans; ++ch)
                {
                    auto& dl = delay[(size_t) ch];
                    float* x = buffer.getWritePointer (ch);
                    dl[(size_t) writePos] = x[i];
                    x[i] = dl[(size_t) i0] + (dl[(size_t) i1] - dl[(size_t) i0]) * fr;
                }
                writePos = (writePos + 1) % len;
            }
        }
        else for (int i = 0; i < n; ++i) smooth += (target - smooth) * k;
        juce::ignoreUnused (startSmooth);
        lastDest = dest;
        at.pressureNow.store (target);
    }
    using P::processBlock;

    // the choice is saved with the Cat: our few values first, then the Cat's own state untouched
    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::MemoryBlock inner;
        P::getStateInformation (inner);
        juce::XmlElement x ("CATAT");
        x.setAttribute ("dest", at.dest.load());
        x.setAttribute ("amount", (double) at.amount.load());
        x.setAttribute ("inner", inner.toBase64Encoding());
        P::copyXmlToBinary (x, dest);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = P::getXmlFromBinary (data, size); x != nullptr && x->hasTagName ("CATAT"))
        {
            at.dest = juce::jlimit (0, 4, x->getIntAttribute ("dest", at.dest.load()));
            at.amount = (float) juce::jlimit (0.0, 1.0, x->getDoubleAttribute ("amount", at.amount.load()));
            juce::MemoryBlock inner;
            inner.fromBase64Encoding (x->getStringAttribute ("inner"));
            P::setStateInformation (inner.getData(), (int) inner.getSize());
        }
        else P::setStateInformation (data, size);   // a project saved before aftertouch existed
    }

private:
    Aftertouch at;
    double sr = 44100;
    float channel = 0, smooth = 0, lfo = 0, lastDb = -1;
    int lastCc = -1, lastDest = -1, writePos = 0;
    std::array<float, 128> poly {};
    std::array<juce::IIRFilter, 2> shelf;
    std::vector<std::vector<float>> delay;
};
} // namespace cat
