#pragma once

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
    juce::String name;
    int designWidth, designHeight;
    float currentScale = 1.0f;
    juce::TextButton sizeButton;                           // "100 %": pick the window size from a list (works in every host)
    void showSizeMenu();
    void setScale (float scale);
    // A / B: two versions of the whole sound to compare (click the other letter; the first visit copies the current one)
    juce::TextButton aButton { "A" }, bButton { "B" };
    std::array<juce::MemoryBlock, 2> abSlots;
    int abActive = 0;
    void switchAB (int to);
    // "Bend 2": the pitch-bend range, when the Cat has a "bendRange" parameter
    juce::TextButton bendButton;
    juce::RangedAudioParameter* bendParam = nullptr;
    void showBendMenu();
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
