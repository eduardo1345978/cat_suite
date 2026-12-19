#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "CatWidgets.h"
#include <functional>

/*  Two Cats in one. When two Cats did nearly the same job, one of them (the guest) became a SECTION of the other
    (the host) - and they play together, not instead of each other:
      Before   the guest works on the sound first, the host gets the result   (Echo-Cat: melt, then echo)
      After    the host first, then the guest                                 (Chop-Cat: chop, then gate)
      Layered  two instruments play the same notes side by side             (Sing-Cat: choir + a lead singer)
    The section has an ON switch and its main knobs right on the host's screen; OPEN shows its whole screen on top
    for the deep stuff (gate steps, a lead singer's score). The saved state holds both. */
namespace cat
{
class GuestSlot
{
public:
    enum Order { Before, After, Layered };

    std::unique_ptr<juce::AudioProcessor> guest;
    Order order = After;
    std::atomic<bool> on { false };
    std::function<void()> onSync;    // message thread: keep the two Cats in step (e.g. the same lyrics)

    void prepare (juce::AudioProcessor& host, double sr, int block)
    {
        if (guest == nullptr) return;
        guest->setPlayConfigDetails (host.getTotalNumInputChannels(), host.getTotalNumOutputChannels(), sr, block);
        guest->prepareToPlay (sr, block);
        scratch.setSize (juce::jmax (2, host.getTotalNumOutputChannels()), juce::jmax (1, block));
    }

    using HostProcess = std::function<void (juce::AudioBuffer<float>&, juce::MidiBuffer&)>;
    void run (juce::AudioProcessor& host, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, const HostProcess& hostProcess)
    {
        // the guest's processing delay (Molten looks ahead a little) counts only while it is on - the DAW is told,
        // so the track stays in time. (None of the hosts has a delay of its own.)
        const int wantLatency = guest != nullptr && on.load() ? guest->getLatencySamples() : 0;
        if (host.getLatencySamples() != wantLatency) host.setLatencySamples (wantLatency);
        if (guest == nullptr || ! on.load()) { hostProcess (buffer, midi); return; }
        guest->setPlayHead (host.getPlayHead());
        if (order == Layered)
        {
            const int n = buffer.getNumSamples(), ch = buffer.getNumChannels();
            if (scratch.getNumChannels() < ch || scratch.getNumSamples() < n) { hostProcess (buffer, midi); return; }   // (never: sized in prepare)
            juce::AudioBuffer<float> side (scratch.getArrayOfWritePointers(), ch, n);
            side.clear();
            juce::MidiBuffer copy (midi);
            hostProcess (buffer, midi);
            guest->processBlock (side, copy);
            for (int c = 0; c < ch; ++c) buffer.addFrom (c, 0, side, c, 0, n);
            return;
        }
        juce::MidiBuffer copy (midi);
        if (order == Before) { guest->processBlock (buffer, copy); hostProcess (buffer, midi); }
        else                 { hostProcess (buffer, midi); guest->processBlock (buffer, copy); }
    }

    // ---- state: <CatMerged on="1"> with both Cats' own states inside, base64. An old state (just the host's) still loads.
    void save (juce::MemoryBlock& dest, const juce::MemoryBlock& hostState) const
    {
        juce::XmlElement x ("CatMerged");
        x.setAttribute ("on", on.load() ? 1 : 0);
        x.setAttribute ("host", hostState.toBase64Encoding());
        if (guest != nullptr) { juce::MemoryBlock g; guest->getStateInformation (g); x.setAttribute ("guest", g.toBase64Encoding()); }
        dest.reset();
        const auto text = "CATMERGE" + x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
        dest.append (text.toRawUTF8(), text.getNumBytesAsUTF8());
    }
    /** Calls loadHost with the host's own part (or with everything, for a state from before the merge). */
    void load (const void* data, int size, const std::function<void (const void*, int)>& loadHost)
    {
        const juce::String text (juce::CharPointer_UTF8 (static_cast<const char*> (data)), (size_t) juce::jmax (0, size));
        if (! text.startsWith ("CATMERGE")) { on = false; loadHost (data, size); return; }
        if (auto x = juce::parseXML (text.substring (8)))
        {
            juce::MemoryBlock h, g;
            h.fromBase64Encoding (x->getStringAttribute ("host"));
            if (h.getSize() > 0) loadHost (h.getData(), (int) h.getSize());
            if (guest != nullptr && g.fromBase64Encoding (x->getStringAttribute ("guest")) && g.getSize() > 0)
                guest->setStateInformation (g.getData(), (int) g.getSize());
            on = x->getIntAttribute ("on", x->getIntAttribute ("mode", 0)) != 0;
        }
    }

private:
    juce::AudioBuffer<float> scratch;
};

/** The host's own screen, with the guest's section as a strip of knobs under it. */
class IntegratedEditor : public juce::Component, private juce::Timer
{
public:
    struct Control { const char* id; const char* caption; const char* tip; };

    IntegratedEditor (GuestSlot& s, std::unique_ptr<juce::Component> hostUi, std::unique_ptr<juce::Component> guestUi,
                      juce::AudioProcessorValueTreeState& guestState, std::vector<Control> controls,
                      const juce::String& sectionName, const juce::String& sectionTip, juce::Colour colour)
        : slot (s), host (std::move (hostUi)), full (std::move (guestUi)), accent (colour)
    {
        addAndMakeVisible (*host);
        onButton.setButtonText (sectionName);
        onButton.setClickingTogglesState (true);
        onButton.setColour (juce::TextButton::buttonOnColourId, accent);
        onButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1c1c22));
        onButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        onButton.setColour (juce::TextButton::textColourOffId, accent);
        onButton.setTooltip (sectionTip + "  (click to switch it on or off)");
        onButton.onClick = [this] { slot.on = onButton.getToggleState(); repaint(); };
        addAndMakeVisible (onButton);
        openButton.setButtonText ("OPEN");
        openButton.setTooltip ("Show everything this section can do on the whole screen (click again to go back)");
        openButton.setColour (juce::TextButton::textColourOffId, accent);
        openButton.onClick = [this] { showFull (! full->isVisible()); };
        addAndMakeVisible (openButton);
        for (auto& c : controls)
        {
            auto* prm = guestState.getParameter (c.id);
            if (prm == nullptr) continue;
            if (dynamic_cast<juce::AudioParameterChoice*> (prm) != nullptr)
            {
                auto* cb = combos.add (new ParamCombo (guestState, c.id, c.caption, nullptr, 0));
                cb->getCombo().setTooltip (c.tip);
                addAndMakeVisible (cb); widgets.push_back (cb);
            }
            else
            {
                auto* ls = sliders.add (new LineSlider (guestState, c.id, c.caption));
                ls->setColours (accent.darker (0.35f), accent);
                ls->getSlider().setTooltip (c.tip);
                addAndMakeVisible (ls); widgets.push_back (ls);
            }
        }
        addChildComponent (*full);
        closeButton.setButtonText ("x  back");
        closeButton.onClick = [this] { showFull (false); };
        addChildComponent (closeButton);
        setSize (host->getWidth(), host->getHeight() + stripH);
        startTimerHz (4);
        timerCallback();
    }

    void paint (juce::Graphics& g) override
    {
        auto strip = getLocalBounds().removeFromBottom (stripH).toFloat();
        g.setColour (juce::Colour (0xff0e0e12)); g.fillRect (strip);
        g.setColour (accent.withAlpha (slot.on.load() ? 0.9f : 0.25f)); g.fillRect (strip.removeFromTop (2.0f));
    }
    void resized() override
    {
        host->setTopLeftPosition (0, 0);
        auto strip = getLocalBounds().removeFromBottom (stripH).reduced (12, 10);
        onButton.setBounds (strip.removeFromLeft (150).reduced (0, 6));
        openButton.setBounds (strip.removeFromRight (70).reduced (0, 6));
        strip.removeFromLeft (14);
        const int n = juce::jmax (1, (int) widgets.size());
        const int w = juce::jmin (170, strip.getWidth() / n);
        for (auto* c : widgets) c->setBounds (strip.removeFromLeft (w).reduced (6, 2));
        // the whole section's screen, scaled to sit over the host's
        const float sc = juce::jmin (1.0f, (float) host->getWidth() / (float) full->getWidth(), (float) host->getHeight() / (float) full->getHeight());
        full->setTransform (juce::AffineTransform::scale (sc).translated ((host->getWidth() - full->getWidth() * sc) * 0.5f, 0.0f));
        closeButton.setBounds (getWidth() - 96, 6, 86, 26);
    }

private:
    void showFull (bool show)
    {
        full->setVisible (show); closeButton.setVisible (show);
        if (show) { full->toFront (false); closeButton.toFront (false); }
        openButton.setToggleState (show, juce::dontSendNotification);
    }
    void timerCallback() override
    {
        if (onButton.getToggleState() != slot.on.load()) { onButton.setToggleState (slot.on.load(), juce::dontSendNotification); repaint(); }
        if (slot.onSync) slot.onSync();
    }
    static constexpr int stripH = 72;
    GuestSlot& slot;
    std::unique_ptr<juce::Component> host, full;
    juce::Colour accent;
    juce::TextButton onButton, openButton, closeButton;
    juce::OwnedArray<LineSlider> sliders;
    juce::OwnedArray<ParamCombo> combos;
    std::vector<juce::Component*> widgets;
};
}
