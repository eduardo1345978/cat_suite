#pragma once

#include "Aftertouch.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include "CatLookAndFeel.h"
#include "ComputerKeyboard.h"

namespace cat
{
/**
    Plug-in window that scales its whole UI as one piece.

    The real editor is laid out once at a fixed design size and drawn through an
    AffineTransform, so every line, curve and letter is re-rendered at the new size
    (vector graphics, no bitmap stretching) and stays sharp at any scale. Drag the
    corner to resize; the aspect ratio is kept. The chosen scale is remembered per
    plug-in (and combines with Windows display scaling, which JUCE applies on top).
*/
/** The one thing every Cat shares on screen: a little cat head + CAT SUITE, bottom-left.
    Each Cat keeps its own look; this says they belong together (like a label on a record). */
class SuiteBadge : public juce::Component, public juce::SettableTooltipClient
{
public:
    SuiteBadge() { setTooltip ("Cat Suite"); }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const auto col = juce::Colour (0xffff8a3d);
        // the head: a rounded face with two ears
        const float s = b.getHeight() - 4.0f, x = b.getX() + 2.0f, y = b.getY() + 2.0f;
        juce::Path head;
        head.startNewSubPath (x, y + s);
        head.lineTo (x, y + s * 0.25f);
        head.lineTo (x + s * 0.28f, y + s * 0.45f);
        head.lineTo (x + s * 0.72f, y + s * 0.45f);
        head.lineTo (x + s, y + s * 0.25f);
        head.lineTo (x + s, y + s);
        head.closeSubPath();
        g.setColour (col);
        g.fillPath (head);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.fillEllipse (x + s * 0.24f, y + s * 0.62f, s * 0.14f, s * 0.14f);
        g.fillEllipse (x + s * 0.62f, y + s * 0.62f, s * 0.14f, s * 0.14f);
        g.setColour (col.withAlpha (0.85f));
        g.setFont (juce::FontOptions (9.0f).withStyle ("Bold"));
        g.drawText ("CAT SUITE", b.withTrimmedLeft (s + 6.0f), juce::Justification::centredLeft);
    }
};

class ScaledEditor : public juce::AudioProcessorEditor, private juce::Timer, private juce::KeyListener
{
public:
    ScaledEditor (juce::AudioProcessor& processor, std::unique_ptr<juce::Component> content, const juce::String& pluginName);
    ~ScaledEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

    static constexpr float minScale = 0.5f, maxScale = 2.5f;

    /** UNDO / REDO for the whole plug-in (knobs, pads, patterns, tunings, presets - everything that is saved).
        After every change you make (when the mouse or the key is let go) a snapshot of the plug-in's state is kept;
        undo / redo step between the snapshots. Ctrl+Z, Ctrl+Shift+Z / Ctrl+Y, or the UndoRedoButtons. */
    bool undo();
    bool redo();
    bool canUndo() const noexcept { return pos > 0; }
    bool canRedo() const noexcept { return pos + 1 < (int) snaps.size(); }
    /** Keep a snapshot now (e.g. right after something that was not a mouse / key action changed the sound). */
    void captureNow();
    /** Hide the small size / A-B buttons in the corner (for a plug-in that is just one knob). */
    void setMinimal() { for (auto* b : { &sizeButton, &aButton, &bButton, &bendButton }) b->setVisible (false); }

private:
    void timerCallback() override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;   // SHIFT + drag on any knob or slider = fine (5x slower)
    juce::Slider* fineSlider = nullptr; int fineOldSensitivity = 0;
    void restore (int index);

    std::vector<juce::MemoryBlock> snaps;
    int pos = -1;
    bool pending = false;
    juce::uint32 lastAction = 0;
    static constexpr int maxSnaps = 100;
    static constexpr size_t maxBytes = 64u * 1024u * 1024u;

    float loadScale() const;
    void saveScale (float scale) const;

    CatLookAndFeel lnf;
    std::unique_ptr<juce::Component> content;
    std::unique_ptr<ComputerKeyboardBar> keyboardBar;     // standalone apps only
    int barHeight = 0;
    static constexpr int footerHeight = 22;   // design pixels, scaled with the window
    juce::String name;
    int designWidth, designHeight;
    float currentScale = 1.0f;
    juce::TextButton sizeButton;                           // "100 %": pick the window size from a list (works in every host)
    void showSizeMenu();
    void setScale (float scale);
    // A / B: two versions of the whole sound to compare (click the other letter; the first visit copies the current one)
    juce::TextButton aButton { "A" }, bButton { "B" };
    SuiteBadge badge;
    std::array<juce::MemoryBlock, 2> abSlots;
    int abActive = 0;
    void switchAB (int to);
    // "Bend 2": the pitch-bend range, when the Cat has a "bendRange" parameter
    juce::TextButton bendButton;
    juce::RangedAudioParameter* bendParam = nullptr;
    void showBendMenu();
    // "AT Bright": what aftertouch (pressing harder on a held key) does in this Cat, with a little pressure meter
    juce::TextButton atButton;
    Aftertouch* at = nullptr;
    float shownPressure = -1.0f;
    juce::Rectangle<int> atMeter;
    void showAtMenu();
};

/** ↶ ↷ for a plug-in's top bar: they work through the ScaledEditor the plug-in sits in. */
class UndoRedoButtons : public juce::Component, private juce::Timer
{
public:
    UndoRedoButtons();
    void resized() override;
private:
    void timerCallback() override;
    ScaledEditor* host() const { return findParentComponentOfClass<ScaledEditor>(); }
    juce::TextButton undoButton, redoButton;
};

} // namespace cat
