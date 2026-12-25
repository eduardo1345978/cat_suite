#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace cat
{
class PresetManager;
class PresetBar;

/** What a preset is, read from its name: one TYPE (Bass, Lead, Pad ...) and some STYLES (Dark, Bright, Ambient ...). */
struct PresetTags
{
    juce::String type;          // "" = no type found
    juce::StringArray styles;
};
PresetTags presetTags (const juce::String& presetName);
const juce::StringArray& presetTypes();
const juce::StringArray& presetStyles();

/** The Arturia-like preset browser: search, TYPE and STYLE filters, favourites, one list.
    Opens over the whole Cat (from the preset name in the top bar). Click = listen, double click / Enter = keep and close. */
class PresetBrowser : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    PresetBrowser (PresetManager&, PresetBar* bar);
    ~PresetBrowser() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;   // click outside the panel = close

    /** Open over the top of the plug-in window that holds `from`. */
    static void open (juce::Component& from, PresetManager&, PresetBar* bar);

private:
    struct Row { juce::String name, key; int factoryIndex; juce::File file; PresetTags tags; bool fav; };
    class Chip;
    void rebuild();
    void load (int row, bool close);
    void close();
    juce::Rectangle<int> panelBounds() const;
    juce::Point<int> typeHeader, styleHeader;
    bool scrolled = false;

    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override { load (row, true); }
    void textEditorTextChanged (juce::TextEditor&) override { rebuild(); }

    PresetManager& manager;
    juce::Component::SafePointer<PresetBar> bar;
    std::vector<Row> all, shown;
    juce::String type;            // "" = all types
    juce::StringArray styles;     // must have all of these
    bool favOnly = false, mineOnly = false;

    juce::TextEditor search;
    juce::ListBox list { "presets", this };
    juce::OwnedArray<Chip> typeChips, styleChips;
    juce::TextButton favButton, mineButton { "MY PRESETS" }, moreButton { "MORE ..." }, closeButton { "x" };
};
}
