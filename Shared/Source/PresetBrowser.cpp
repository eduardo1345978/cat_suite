#include "PresetBrowser.h"
#include "PresetBar.h"

namespace cat
{
namespace
{
const juce::Colour bg (0xff15161a), panel (0xff1d1f24), line (0xff2c2f36), ink (0xffeceef2), dim (0xff8b909a), hot (0xffff8a3d);

// which words in a name mean which TYPE (the first that matches wins) ...
const std::vector<std::pair<juce::String, juce::StringArray>> typeWords {
    { "Bass",    { "bass", "sub", "808", "wobble", "reese" } },
    { "Lead",    { "lead", "solo", "saw lead", "squeal", "scream" } },
    { "Pad",     { "pad", "strings", "choir", "swell", "wash", "cloud", "fog", "haze", "drone", "ambient", "dreamy", "horizon" } },
    { "Keys",    { "keys", "piano", "rhodes", "organ", "ep ", "e-piano", "clav", "toy piano" } },
    { "Pluck",   { "pluck", "harp", "kalimba", "marimba", "pizz", "music box" } },
    { "Bell",    { "bell", "chime", "glass", "crystal", "vibes", "gong" } },
    { "Arp",     { "arp", "seq", "sequence", "pattern", "machine", "groove", "loop", "pulse" } },
    { "Drums",   { "drum", "kick", "snare", "hat", "perc", "beat", "kit", "break", "trap", "boom", "tom" } },
    { "Voice",   { "voice", "vocal", "sing", "choir", "talk", "vowel", "meow", "mew", "purr", "hallelujah" } },
    { "FX",      { "fx", "riser", "noise", "radio", "glitch", "drop", "sweep", "impact", "siren", "alarm", "laser" } },
    { "Chords",  { "chord", "progression", "jazz", "neo soul", "gospel" } },
};
// ... and which words mean which STYLES (all that match)
const std::vector<std::pair<juce::String, juce::StringArray>> styleWords {
    { "Dark",       { "dark", "night", "deep", "shadow", "black", "crypt", "abyss", "grim", "horror", "basement" } },
    { "Bright",     { "bright", "shiny", "sun", "gold", "sparkle", "crystal", "glass", "chrome", "light" } },
    { "Warm",       { "warm", "velvet", "soft", "analog", "tape", "vintage", "butter", "honey", "cozy" } },
    { "Ambient",    { "ambient", "space", "cloud", "fog", "dream", "drift", "float", "horizon", "wash", "moon", "snow" } },
    { "Aggressive", { "hard", "dirty", "acid", "distort", "scream", "brutal", "angry", "growl", "fat", "industrial" } },
    { "Lo-Fi",      { "lofi", "lo-fi", "dusty", "old", "vinyl", "rust", "cassette", "modem", "8-bit", "chip" } },
    { "Retro",      { "retro", "80s", "70s", "vintage", "classic", "disco", "funk" } },
    { "Weird",      { "weird", "glitch", "alien", "strange", "chaos", "random", "living", "never", "cellular" } },
    { "Cinematic",  { "cinematic", "epic", "film", "orchestra", "tension", "hall", "cathedral", "temple" } },
};
}

const juce::StringArray& presetTypes()
{
    static const juce::StringArray t = [] { juce::StringArray a; for (auto& [n, w] : typeWords) a.add (n); return a; }();
    return t;
}

const juce::StringArray& presetStyles()
{
    static const juce::StringArray s = [] { juce::StringArray a; for (auto& [n, w] : styleWords) a.add (n); return a; }();
    return s;
}

PresetTags presetTags (const juce::String& presetName)
{
    PresetTags t;
    // a name like "Pad: Wide Space Pad" carries its type in front of the colon
    const auto low = " " + presetName.toLowerCase().replaceCharacters (":_-/()", "      ") + " ";
    for (auto& [name, words] : typeWords)
    {
        for (auto& w : words) if (low.contains (" " + w) ) { t.type = name; break; }
        if (t.type.isNotEmpty()) break;
    }
    for (auto& [name, words] : styleWords)
        for (auto& w : words) if (low.contains (" " + w)) { t.styles.addIfNotAlreadyThere (name); break; }
    return t;
}

//==============================================================================
/** A small round-cornered filter button (TYPE / STYLE). */
class PresetBrowser::Chip : public juce::Component
{
public:
    Chip (juce::String t, std::function<void()> click) : text (std::move (t)), onClick (std::move (click)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (on ? hot : (hover ? line.brighter (0.2f) : line));
        if (on) g.fillRoundedRectangle (r, r.getHeight() * 0.5f); else g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        g.setColour (on ? juce::Colour (0xff1b0803) : ink.withAlpha (0.85f));
        g.setFont (juce::FontOptions (12.5f).withStyle (on ? "Bold" : "Regular"));
        g.drawFittedText (text, getLocalBounds(), juce::Justification::centred, 1, 0.7f);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    juce::String text;
    bool on = false, hover = false;
    std::function<void()> onClick;
};

//==============================================================================
PresetBrowser::PresetBrowser (PresetManager& m, PresetBar* b) : manager (m), bar (b)
{
    setWantsKeyboardFocus (true);
    search.setTextToShowWhenEmpty ("Search presets ...", dim);
    search.setColour (juce::TextEditor::backgroundColourId, bg);
    search.setColour (juce::TextEditor::outlineColourId, line);
    search.setColour (juce::TextEditor::focusedOutlineColourId, hot);
    search.setColour (juce::TextEditor::textColourId, ink);
    search.setFont (juce::FontOptions (15.0f));
    search.addListener (this);
    search.onReturnKey = [this] { if (! shown.empty()) load (juce::jmax (0, list.getSelectedRow()), true); };
    search.onEscapeKey = [this] { close(); };
    addAndMakeVisible (search);

    for (auto& t : presetTypes())
        addAndMakeVisible (typeChips.add (new Chip (t, [this, t] { type = (type == t ? juce::String() : t); rebuild(); })));
    for (auto& s : presetStyles())
        addAndMakeVisible (styleChips.add (new Chip (s, [this, s] { if (styles.contains (s)) styles.removeString (s); else styles.add (s); rebuild(); })));

    for (auto* btn : { &favButton, &mineButton, &moreButton, &closeButton })
    {
        btn->setColour (juce::TextButton::buttonColourId, panel);
        btn->setColour (juce::TextButton::buttonOnColourId, hot);
        btn->setColour (juce::TextButton::textColourOffId, ink);
        btn->setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1b0803));
        addAndMakeVisible (*btn);
    }
    favButton.setButtonText (juce::String::fromUTF8 ("\xe2\x99\xa5 FAVOURITES"));
    favButton.setClickingTogglesState (true);
    favButton.onClick = [this] { favOnly = favButton.getToggleState(); rebuild(); };
    mineButton.setClickingTogglesState (true);
    mineButton.onClick = [this] { mineOnly = mineButton.getToggleState(); rebuild(); };
    moreButton.setTooltip ("Chains, save, delete, presets folder ...");
    moreButton.onClick = [this] { if (bar != nullptr) bar->showMenu(); };
    closeButton.onClick = [this] { close(); };

    list.setColour (juce::ListBox::backgroundColourId, bg);
    list.setRowHeight (30);
    addAndMakeVisible (list);

    for (const auto& it : manager.items (false))
        all.push_back ({ it.name, it.key, it.factoryIndex, it.file, presetTags (it.name), manager.isFavourite (it.key) });
    rebuild();
}

PresetBrowser::~PresetBrowser() = default;

void PresetBrowser::open (juce::Component& from, PresetManager& m, PresetBar* bar)
{
    // over the whole plug-in window (the Cat's ScaledEditor, so it is sharp and not scaled twice)
    juce::Component* host = from.findParentComponentOfClass<ScaledEditor>();
    if (host == nullptr) host = from.getTopLevelComponent();
    if (host == nullptr) return;
    for (auto* c : host->getChildren()) if (dynamic_cast<PresetBrowser*> (c) != nullptr) return;   // already open
    auto* b = new PresetBrowser (m, bar);
    host->addAndMakeVisible (b);
    b->setBounds (host->getLocalBounds());
    b->toFront (true);
    b->search.grabKeyboardFocus();
}

void PresetBrowser::close()
{
    auto* self = this;
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PresetBrowser> (self)] { delete safe.getComponent(); });
    setVisible (false);
}

void PresetBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! panelBounds().contains (e.getPosition())) close();
}

bool PresetBrowser::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

void PresetBrowser::rebuild()
{
    const auto q = search.getText().trim().toLowerCase();
    shown.clear();
    for (auto& r : all)
    {
        r.fav = manager.isFavourite (r.key);
        if (favOnly && ! r.fav) continue;
        if (mineOnly && r.factoryIndex >= 0) continue;
        if (type.isNotEmpty() && r.tags.type != type) continue;
        bool ok = true;
        for (auto& s : styles) if (! r.tags.styles.contains (s)) ok = false;
        if (! ok) continue;
        if (q.isNotEmpty() && ! r.name.toLowerCase().contains (q) && ! r.tags.type.toLowerCase().contains (q)) continue;
        shown.push_back (r);
    }
    for (auto* c : typeChips) { c->on = c->text == type; c->repaint(); }
    for (auto* c : styleChips) { c->on = styles.contains (c->text); c->repaint(); }
    list.updateContent();
    const auto key = manager.currentKey();
    for (int i = 0; i < (int) shown.size(); ++i)
        if (shown[(size_t) i].key == key) { list.selectRow (i, false, true); list.scrollToEnsureRowIsOnscreen (i); }
    list.repaint();
    repaint();
}

void PresetBrowser::load (int row, bool shouldClose)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& r = shown[(size_t) row];
    if (r.factoryIndex >= 0) manager.applyFactory (r.factoryIndex); else manager.loadUser (r.file);
    list.repaint();
    if (shouldClose) close();
}

void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    // a click on the heart = favourite; anywhere else = listen to the preset
    if (e.x > list.getWidth() - 44 && juce::isPositiveAndBelow (row, (int) shown.size()))
    {
        manager.toggleFavourite (shown[(size_t) row].key);
        rebuild();
        return;
    }
    load (row, false);
}

void PresetBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&) { load (row, true); }

void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& r = shown[(size_t) row];
    const bool current = r.key == manager.currentKey();
    if (selected || current) { g.setColour (hot.withAlpha (current ? 0.22f : 0.12f)); g.fillRect (0, 0, w, h); }
    if (current) { g.setColour (hot); g.fillRect (0, 0, 3, h); }
    g.setColour (line); g.fillRect (0, h - 1, w, 1);
    g.setColour (ink);
    g.setFont (juce::FontOptions (14.5f).withStyle (current ? "Bold" : "Regular"));
    g.drawFittedText (r.name, 14, 0, w / 2 - 20, h, juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (dim);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (r.tags.type.isNotEmpty() ? r.tags.type : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")), w / 2, 0, 90, h, juce::Justification::centredLeft);
    g.drawFittedText (r.tags.styles.joinIntoString (", ") + (r.factoryIndex < 0 ? (r.tags.styles.isEmpty() ? "my preset" : ", my preset") : ""),
                      w / 2 + 96, 0, w / 2 - 150, h, juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (r.fav ? hot : dim.withAlpha (0.4f));
    g.setFont (juce::FontOptions (17.0f));
    g.drawText (juce::String::fromUTF8 (r.fav ? "\xe2\x99\xa5" : "\xe2\x99\xa1"), w - 44, 0, 34, h, juce::Justification::centred);
}

juce::Rectangle<int> PresetBrowser::panelBounds() const
{
    return getLocalBounds().reduced (juce::jmax (12, getWidth() / 14), juce::jmax (12, getHeight() / 12));
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));
    const auto p = panelBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (p.translated (0, 6), 12.0f);
    g.setColour (panel);
    g.fillRoundedRectangle (p, 12.0f);
    g.setColour (line);
    g.drawRoundedRectangle (p, 12.0f, 1.0f);

    auto r = panelBounds().reduced (18);
    g.setColour (ink);
    g.setFont (juce::FontOptions (18.0f).withStyle ("Bold"));
    g.drawText ("PRESETS", r.removeFromTop (30).removeFromLeft (200), juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
    g.drawText ("TYPE", typeHeader.x, typeHeader.y, 200, 16, juce::Justification::centredLeft);
    g.drawText ("STYLE", styleHeader.x, styleHeader.y, 200, 16, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String ((int) shown.size()) + " of " + juce::String ((int) all.size()) + " presets   -   click = listen, double click = keep",
                panelBounds().reduced (18).removeFromBottom (18), juce::Justification::centredRight);
}

void PresetBrowser::resized()
{
    auto r = panelBounds().reduced (18);
    auto top = r.removeFromTop (30);
    closeButton.setBounds (top.removeFromRight (30));
    top.removeFromRight (8);
    moreButton.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    mineButton.setBounds (top.removeFromRight (110));
    top.removeFromRight (8);
    favButton.setBounds (top.removeFromRight (120));
    top.removeFromLeft (120);
    search.setBounds (top.reduced (8, 0));
    r.removeFromTop (24);
    r.removeFromBottom (24);

    auto side = r.removeFromLeft (200);
    typeHeader = side.getPosition();
    side.removeFromTop (22);
    auto chipGrid = [] (juce::OwnedArray<Chip>& chips, juce::Rectangle<int>& area)
    {
        for (int i = 0; i < chips.size(); ++i)
        {
            const int col = i % 2, rowI = i / 2;
            chips[i]->setBounds (area.getX() + col * 98, area.getY() + rowI * 32, 94, 26);
        }
        area.removeFromTop (((chips.size() + 1) / 2) * 32);
    };
    chipGrid (typeChips, side);
    side.removeFromTop (12);
    styleHeader = side.getPosition();
    side.removeFromTop (22);
    chipGrid (styleChips, side);

    r.removeFromLeft (16);
    list.setBounds (r);
    if (! scrolled && ! r.isEmpty()) { scrolled = true; rebuild(); }   // now the list has a size: show the preset that is loaded
}
}
