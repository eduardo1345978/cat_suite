#include "ScaledEditor.h"

namespace cat
{
namespace
{
    juce::PropertiesFile::Options settingsOptions (const juce::String& pluginName)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = pluginName;
        o.folderName = "CatSuite";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        return o;
    }
}

ScaledEditor::ScaledEditor (juce::AudioProcessor& p, std::unique_ptr<juce::Component> c, const juce::String& pluginName)
    : AudioProcessorEditor (p), content (std::move (c)), name (pluginName)
{
    setLookAndFeel (&lnf);

    // The editor sets its own design size in its constructor
    designWidth = juce::jmax (1, content->getWidth());
    designHeight = juce::jmax (1, content->getHeight());
    addAndMakeVisible (*content);

    // Standalone app: play the instrument from the computer keyboard
    if (p.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        if (auto* target = dynamic_cast<ComputerKeyboardTarget*> (&p))
        {
            keyboardBar = std::make_unique<ComputerKeyboardBar> (target->keyboardState);
            barHeight = ComputerKeyboardBar::height;
            addAndMakeVisible (*keyboardBar);
            addKeyListener (keyboardBar.get());
            setWantsKeyboardFocus (true);
        }
    // every Cat gets the same thin footer under its own screen: the Cat Suite badge, size, A / B, bend.
    // (it used to float over the Cat and covered keys / labels in the bottom-left corner)
    barHeight += footerHeight;
    const int fullHeight = designHeight + barHeight;

    // Read before setting limits: JUCE resizes (and calls resized()) while limits are applied
    const float initialScale = loadScale();

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (designWidth * minScale), juce::roundToInt (fullHeight * minScale),
                     juce::roundToInt (designWidth * maxScale), juce::roundToInt (fullHeight * maxScale));
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio ((double) designWidth / (double) fullHeight);

    // the size button: some hosts let you shrink a plug-in window by its edge but not grow it back -
    // this always can. It sits in the bottom-left corner, small and quiet.
    sizeButton.setTooltip ("Window size");
    sizeButton.setAlpha (0.55f);
    sizeButton.onClick = [this] { showSizeMenu(); };
    addAndMakeVisible (sizeButton);
    addAndMakeVisible (badge);
    badge.setAlpha (0.75f);
    for (auto* b : { &aButton, &bButton })
    {
        b->setAlpha (0.55f);
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4a6fa5));
        addAndMakeVisible (b);
    }
    aButton.setTooltip ("A / B: compare two versions of the sound. Click B, change things, click A to hear the first again.");
    bButton.setTooltip (aButton.getTooltip());
    aButton.setToggleState (true, juce::dontSendNotification);
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (r->getParameterID() == "bendRange") bendParam = r;
    if (bendParam != nullptr)
    {
        bendButton.setAlpha (0.55f);
        bendButton.setTooltip ("Pitch-bend range: how far the pitch wheel bends, up and down");
        bendButton.onClick = [this] { showBendMenu(); };
        addAndMakeVisible (bendButton);
    }
    if (auto* host = dynamic_cast<AftertouchHost*> (&p))
    {
        at = &host->aftertouch();
        atButton.setAlpha (0.7f);
        atButton.setTooltip ("Aftertouch: press harder on a held key and the sound reacts (MicroFreak, Keystep ...). Click to choose what it does and how much.");
        atButton.onClick = [this] { showAtMenu(); };
        addAndMakeVisible (atButton);
    }
    aButton.onClick = [this] { switchAB (0); };
    bButton.onClick = [this] { switchAB (1); };

    currentScale = initialScale;
    setSize (juce::roundToInt (designWidth * initialScale), juce::roundToInt (fullHeight * initialScale));

    // undo / redo: the starting point, then a snapshot after every change
    captureNow();
    content->addMouseListener (this, true);
    addKeyListener (this);
    content->addKeyListener (this);
    startTimer (60);
}

void ScaledEditor::captureNow()
{
    juce::MemoryBlock mb;
    processor.getStateInformation (mb);
    if (pos >= 0 && snaps[(size_t) pos] == mb) return;            // nothing changed
    snaps.resize ((size_t) (pos + 1));                             // a new change throws away the redo steps
    snaps.push_back (std::move (mb));
    size_t bytes = 0; for (auto& b : snaps) bytes += b.getSize();
    while (snaps.size() > 2 && ((int) snaps.size() > maxSnaps || bytes > maxBytes)) { bytes -= snaps.front().getSize(); snaps.erase (snaps.begin()); }
    pos = (int) snaps.size() - 1;
}

void ScaledEditor::restore (int index)
{
    pos = index;
    processor.setStateInformation (snaps[(size_t) pos].getData(), (int) snaps[(size_t) pos].getSize());
    pending = false;
    content->repaint();
}

bool ScaledEditor::undo()
{
    captureNow();                       // a change still waiting to be kept is kept first (so undo takes back exactly it)
    if (! canUndo()) return false;
    restore (pos - 1);
    return true;
}

bool ScaledEditor::redo()
{
    if (! canRedo()) return false;
    restore (pos + 1);
    return true;
}

void ScaledEditor::mouseUp (const juce::MouseEvent&)
{
    pending = true; lastAction = juce::Time::getMillisecondCounter();
    if (fineSlider != nullptr) { fineSlider->setMouseDragSensitivity (fineOldSensitivity); fineSlider = nullptr; }
}

void ScaledEditor::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isShiftDown()) return;
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (auto* s = dynamic_cast<juce::Slider*> (c))
        {
            fineSlider = s;
            fineOldSensitivity = s->getMouseDragSensitivity();
            s->setMouseDragSensitivity (fineOldSensitivity * 5);
            return;
        }
}

void ScaledEditor::switchAB (int to)
{
    if (to == abActive) return;
    processor.getStateInformation (abSlots[(size_t) abActive]);
    if (abSlots[(size_t) to].isEmpty()) abSlots[(size_t) to] = abSlots[(size_t) abActive];   // B starts as a copy of A
    else processor.setStateInformation (abSlots[(size_t) to].getData(), (int) abSlots[(size_t) to].getSize());
    abActive = to;
    aButton.setToggleState (abActive == 0, juce::dontSendNotification);
    bButton.setToggleState (abActive == 1, juce::dontSendNotification);
    pending = true; lastAction = juce::Time::getMillisecondCounter();
    content->repaint();
}

bool ScaledEditor::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    const bool cmd = k.getModifiers().isCommandDown();
    if (cmd && k.getKeyCode() == 'Z' && ! k.getModifiers().isShiftDown()) { undo(); return true; }
    if (cmd && ((k.getKeyCode() == 'Z' && k.getModifiers().isShiftDown()) || k.getKeyCode() == 'Y')) { redo(); return true; }
    pending = true; lastAction = juce::Time::getMillisecondCounter();
    return false;
}

void ScaledEditor::timerCallback()
{
    if (at != nullptr)
    {
        const auto txt = "AT " + Aftertouch::destNames()[juce::jlimit (0, 4, at->dest.load())].upToFirstOccurrenceOf (" ", false, false);
        if (atButton.getButtonText() != txt) atButton.setButtonText (txt);
        const float pr = at->pressureNow.load();
        if (std::abs (pr - shownPressure) > 0.01f) { shownPressure = pr; repaint (atMeter); }
    }
    // keep the snapshot a moment after the last click / drag / key - not while a knob is still being turned
    if (pending && ! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()
        && juce::Time::getMillisecondCounter() - lastAction > 250)
    {
        pending = false;
        captureNow();
    }
}

//==============================================================================
UndoRedoButtons::UndoRedoButtons()
{
    undoButton.setButtonText (juce::String::fromUTF8 ("\xe2\x86\xb6"));
    redoButton.setButtonText (juce::String::fromUTF8 ("\xe2\x86\xb7"));
    undoButton.setTooltip ("Undo (Ctrl+Z)");
    redoButton.setTooltip ("Redo (Ctrl+Shift+Z / Ctrl+Y)");
    undoButton.onClick = [this] { if (auto* h = host()) h->undo(); };
    redoButton.onClick = [this] { if (auto* h = host()) h->redo(); };
    for (auto* b : { &undoButton, &redoButton }) { b->setEnabled (false); addAndMakeVisible (b); }
    startTimer (150);
}

void UndoRedoButtons::resized()
{
    auto r = getLocalBounds();
    undoButton.setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (1, 0));
    redoButton.setBounds (r.reduced (1, 0));
}

void UndoRedoButtons::timerCallback()
{
    auto* h = host();
    undoButton.setEnabled (h != nullptr && h->canUndo());
    redoButton.setEnabled (h != nullptr && h->canRedo());
}

ScaledEditor::~ScaledEditor()
{
    stopTimer();
    removeKeyListener (this);
    if (content != nullptr) { content->removeKeyListener (this); content->removeMouseListener (this); }
    saveScale (currentScale);
    if (keyboardBar != nullptr) removeKeyListener (keyboardBar.get());
    keyboardBar.reset();
    content.reset();
    setLookAndFeel (nullptr);
}

void ScaledEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);
    // the footer: one dark strip with a hairline, the same in every Cat
    auto foot = getLocalBounds().removeFromBottom (juce::roundToInt ((float) footerHeight * currentScale));
    g.setColour (juce::Colour (0xff111114));
    g.fillRect (foot);
    g.setColour (juce::Colour (0xffff8a3d).withAlpha (0.35f));
    g.fillRect (foot.removeFromTop (1));
    // how hard the key is pressed right now
    if (at != nullptr && ! atMeter.isEmpty())
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRect (atMeter);
        g.setColour (juce::Colour (0xffff8a3d));
        g.fillRect (atMeter.withWidth (juce::roundToInt ((float) atMeter.getWidth() * juce::jlimit (0.0f, 1.0f, shownPressure))));
    }
}

void ScaledEditor::resized()
{
    currentScale = juce::jlimit (minScale, maxScale, (float) getWidth() / (float) designWidth);
    content->setBounds (0, 0, designWidth, designHeight);
    sizeButton.setButtonText (juce::String (juce::roundToInt (currentScale * 100.0f)) + " %");
    // the shared corner: the Cat Suite badge, then window size, A / B and pitch bend
    const int bx = sizeButton.isVisible() ? 0 : -86;
    const int footPx = juce::roundToInt ((float) footerHeight * currentScale);
    const int fy = getHeight() - footPx + juce::jmax (0, (footPx - 16) / 2);   // centred in the footer
    badge.setBounds (4, fy, 70, 16); badge.toFront (false);
    sizeButton.setBounds (74, fy, 44, 16);
    sizeButton.toFront (false);
    aButton.setBounds (120 + bx, fy, 18, 16); aButton.toFront (false);
    bButton.setBounds (140 + bx, fy, 18, 16); bButton.toFront (false);
    if (bendParam != nullptr)
    {
        bendButton.setButtonText ("Bend " + bendParam->getCurrentValueAsText().upToFirstOccurrenceOf (" ", false, false));
        bendButton.setBounds (160, fy, 52, 16); bendButton.toFront (false);
    }
    if (at != nullptr)
    {
        const int ax = bendParam != nullptr ? 216 : 162;
        atButton.setBounds (ax, fy, 72, 16); atButton.toFront (false);
        atMeter = { ax + 76, fy + 5, 40, 6 };
    }
    content->setTransform (juce::AffineTransform::scale (currentScale));
    if (keyboardBar != nullptr)
    {
        keyboardBar->setBounds (0, designHeight, designWidth, barHeight - footerHeight);
        keyboardBar->setTransform (juce::AffineTransform::scale (currentScale));
    }
}

void ScaledEditor::setScale (float scale)
{
    scale = juce::jlimit (minScale, maxScale, scale);
    setSize (juce::roundToInt ((float) designWidth * scale), juce::roundToInt ((float) (designHeight + barHeight) * scale));
    saveScale (scale);
}

void ScaledEditor::showSizeMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Window size");
    int id = 1;
    for (float s : { 0.5f, 0.66f, 0.75f, 0.85f, 1.0f, 1.15f, 1.25f, 1.5f, 1.75f, 2.0f })
    {
        m.addItem (id, juce::String (juce::roundToInt (s * 100.0f)) + " %", true, std::abs (s - currentScale) < 0.02f);
        ++id;
    }
    m.addSeparator();
    m.addItem (100, "Fit the screen");
    juce::Component::SafePointer<ScaledEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sizeButton), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        static const float sizes[] { 0.5f, 0.66f, 0.75f, 0.85f, 1.0f, 1.15f, 1.25f, 1.5f, 1.75f, 2.0f };
        if (r >= 1 && r <= 10) { safe->setScale (sizes[r - 1]); return; }
        // the biggest size that fits the screen the window is on (with room for the host's title bar)
        if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (safe->getScreenBounds()))
        {
            const auto area = d->userArea.reduced (20, 60);
            safe->setScale (juce::jmin ((float) area.getWidth() / (float) safe->designWidth,
                                        (float) area.getHeight() / (float) (safe->designHeight + safe->barHeight)));
        }
    });
}

void ScaledEditor::showAtMenu()
{
    if (at == nullptr) return;
    juce::PopupMenu m, amt;
    m.addSectionHeader ("Aftertouch does");
    const juce::StringArray tips { "nothing", "opens the sound", "the pitch shivers", "the note gets louder", "the mod wheel (CC 1)" };
    for (int i = 0; i < 5; ++i)
        m.addItem (1 + i, Aftertouch::destNames()[i] + "  -  " + tips[i], true, at->dest.load() == i);
    for (int i = 1; i <= 4; ++i)
        amt.addItem (10 + i, juce::String (i * 25) + " %", true, juce::roundToInt (at->amount.load() * 4.0f) == i);
    m.addSubMenu ("How much", amt);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&atButton), [this] (int r)
    {
        if (r >= 1 && r <= 5) at->dest = r - 1;
        else if (r >= 11 && r <= 14) at->amount = (float) (r - 10) * 0.25f;
        timerCallback();
    });
}

void ScaledEditor::showBendMenu()
{
    if (bendParam == nullptr) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Pitch-bend range");
    const auto choices = bendParam->getAllValueStrings();
    const int now = juce::roundToInt (bendParam->convertFrom0to1 (bendParam->getValue()));
    for (int i = 0; i < choices.size(); ++i) m.addItem (i + 1, "+- " + choices[i], true, i == now);
    juce::Component::SafePointer<ScaledEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bendButton), [safe] (int r)
    {
        if (safe == nullptr || r <= 0 || safe->bendParam == nullptr) return;
        safe->bendParam->beginChangeGesture();
        safe->bendParam->setValueNotifyingHost (safe->bendParam->convertTo0to1 ((float) (r - 1)));
        safe->bendParam->endChangeGesture();
        safe->resized();
    });
}

void ScaledEditor::parentHierarchyChanged()
{
    // take the keys as soon as the app window opens
    if (keyboardBar != nullptr)
    {
        juce::Component::SafePointer<ScaledEditor> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr && safe->isShowing()) safe->grabKeyboardFocus(); });
    }
}

float ScaledEditor::loadScale() const
{
    juce::PropertiesFile settings (settingsOptions (name));
    return juce::jlimit (minScale, maxScale, (float) settings.getDoubleValue ("uiScale", 1.0));
}

void ScaledEditor::saveScale (float scale) const
{
    // in Cat Hub the Hub sizes the window to its tab: don't let that change the size you chose in Cubase
    const auto host = juce::File (juce::PluginHostType::getHostPath()).getFileNameWithoutExtension();
    if (host.containsIgnoreCase ("Cat-Hub") || host.containsIgnoreCase ("CatHub") || host.containsIgnoreCase ("Cat Hub")) return;
    juce::PropertiesFile settings (settingsOptions (name));
    settings.setValue ("uiScale", (double) scale);
    settings.saveIfNeeded();
}

} // namespace cat
