#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace cat
{

/** The MOD WHEEL (MIDI CC 1) and AFTERTOUCH moves one chosen parameter of a Cat, between `lo` and `hi` of its range (0..1).
    Wheel down = lo, wheel up = hi. It only acts once the wheel has really moved, so a project opens with the knobs
    as they were saved. The audio thread only stores the wheel; the parameter is set on the message thread
    (like a hand on the knob), so the host records it as automation. A CC 1 that MIDI-learn has taken is not seen here.

        cat::ModWheel modWheel { *this, "cutoff", 0.3f, 1.0f };   // in the processor
        modWheel.process (midi);                                  // in processBlock, after midiLearn.processMidi */
class ModWheel : private juce::Timer
{
public:
    ModWheel (juce::AudioProcessor& p, juce::String paramID, float lo = 0.0f, float hi = 1.0f)
        : processor (p), id (std::move (paramID)), low (lo), high (hi)
    {
        startTimerHz (60);
    }
    ~ModWheel() override { stopTimer(); }

    /** Audio thread: notice CC 1 (the newest value in this block wins). The MIDI itself is left alone. */
    void process (const juce::MidiBuffer& midi) noexcept
    {
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isControllerOfType (1)) { wheel = (float) msg.getControllerValue() / 127.0f; pending.store (wheel); }
            // AFTERTOUCH (pressing a held key harder) moves the same knob, up from where the wheel left it
            else if (msg.isChannelPressure() || msg.isAftertouch())
            {
                const float t = (float) (msg.isChannelPressure() ? msg.getChannelPressureValue() : msg.getAfterTouchValue()) / 127.0f;
                pending.store (juce::jmax (t, wheel));
            }
        }
    }

    const juce::String& getParameterID() const { return id; }
    juce::String getParameterName() const { if (auto* p = find()) return p->getName (40); return {}; }

private:
    juce::RangedAudioParameter* find() const
    {
        for (auto* prm : processor.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (r->getParameterID() == id) return r;
        return nullptr;
    }

    void timerCallback() override
    {
        const float w = pending.exchange (-1.0f);
        if (w < 0.0f) return;
        if (param == nullptr) param = find();
        if (param == nullptr) return;
        const float v = juce::jlimit (0.0f, 1.0f, low + (high - low) * w);
        if (std::abs (param->getValue() - v) > 1.0e-4f)
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (v);
            param->endChangeGesture();
        }
    }

    juce::AudioProcessor& processor;
    juce::String id;
    float low, high;
    juce::RangedAudioParameter* param = nullptr;
    std::atomic<float> pending { -1.0f };
    float wheel = 0.0f;   // audio thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModWheel)
};

} // namespace cat
