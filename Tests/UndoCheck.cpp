// Undo / redo through the ScaledEditor every Cat sits in: change something, undo brings it back, redo takes it again,
// a new change after undo throws the redo away. Runs on Chord-Cat (knobs) and on its pads (non-knob state).
#include "PluginProcessor.h"
#include "ScaledEditor.h"
#include <cstdio>

using namespace juce;
static int failures = 0;
static void check (bool ok, const String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++failures; }

int main()
{
    ScopedJuceInitialiser_GUI gui;
    ChordCatProcessor p;
    p.setPlayConfigDetails (0, 2, 48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    auto* se = dynamic_cast<cat::ScaledEditor*> (ed.get());
    check (se != nullptr, "the editor is a ScaledEditor");
    if (se == nullptr) return 1;
    auto* prm = p.apvts.getParameter ("transpose");
    const float v0 = prm->getValue();
    check (! se->canUndo() && ! se->canRedo(), "a new window: nothing to undo or redo");

    prm->setValueNotifyingHost (prm->convertTo0to1 (5.0f)); se->captureNow();
    prm->setValueNotifyingHost (prm->convertTo0to1 (-3.0f)); se->captureNow();
    check (se->canUndo(), "after 2 changes: undo is possible");
    se->undo();
    check (std::abs (prm->convertFrom0to1 (prm->getValue()) - 5.0f) < 0.01f, "UNDO: back to the first change (+5)");
    se->undo();
    check (std::abs (prm->getValue() - v0) < 0.001f, "UNDO again: back to the start");
    check (! se->canUndo() && se->canRedo(), "at the start: no more undo, redo possible");
    se->redo(); se->redo();
    check (std::abs (prm->convertFrom0to1 (prm->getValue()) + 3.0f) < 0.01f, "REDO twice: the last change (-3) is back");
    se->undo();
    prm->setValueNotifyingHost (prm->convertTo0to1 (7.0f)); se->captureNow();
    check (! se->canRedo(), "a new change after undo: the old redo is gone");
    se->captureNow();
    se->undo();
    check (std::abs (prm->convertFrom0to1 (prm->getValue()) - 5.0f) < 0.01f, "the same state twice is kept once (undo goes one real step back)");

    // a change that is not a knob: a preset (everything) - undo brings the old sound back
    MemoryBlock before; p.getStateInformation (before);
    p.setCurrentProgram (3); se->captureNow();
    se->undo();
    MemoryBlock after; p.getStateInformation (after);
    check (before == after, "UNDO after loading a preset: exactly the sound before it");

    ed.reset();
    std::printf ("\n%s\n", failures == 0 ? "ALL UNDO CHECKS PASSED" : (String (failures) + " FAILED").toRawUTF8());
    return failures == 0 ? 0 : 1;
}
