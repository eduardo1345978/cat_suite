#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 1000, designH = 760;
const Colour bg (0xff0f1012), ink (0xffeceef2), dim (0xff8a8f99), hot (0xffff6a4d);
Colour col (const canvas::Rgb& c) { return Colour::fromFloatRGBA (c.r, c.g, c.b, 1.0f); }
}

//==============================================================================
CanvasView::CanvasView (SynesthesiaProcessor& p) : processor (p)
{
    setTooltip ("An invisible line reads the picture: its brightness is the wave you hear. Drag up / down to read another part.");
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void CanvasView::update()
{
    pulse = processor.pulse.load();
    // how many REAL pixels the picture covers: window size x the Windows display scale (150 %, 200 % on 4K ...)
    float scale = Component::getApproximateScaleFactorForComponent (this);
    if (isShowing())
        if (auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())) scale *= (float) d->scale;
    processor.wantWidth.store (roundToInt ((float) getWidth() * scale));
    const int v = processor.pictureVersion.load();
    if (v != seen)
    {
        seen = v;
        processor.copyPicture (pic);
        if ((int) pic.rgb.size() == pic.w * pic.h)
        {
            if (image.getWidth() != pic.w || image.getHeight() != pic.h) image = Image (Image::RGB, pic.w, pic.h, false);
            Image::BitmapData bd (image, Image::BitmapData::writeOnly);
            for (int y = 0; y < pic.h; ++y)
                for (int x = 0; x < pic.w; ++x)
                    bd.setPixelColour (x, y, col (pic.rgb[(size_t) (y * pic.w + x)]));
        }
    }
    repaint();
}

void CanvasView::setScan (const MouseEvent& e)
{
    if (auto* prm = processor.apvts.getParameter ("scan"))
    {
        if (! dragging) { prm->beginChangeGesture(); dragging = true; }
        prm->setValueNotifyingHost (jlimit (0.0f, 1.0f, (float) e.y / (float) getHeight()));
    }
}

void CanvasView::mouseUp (const MouseEvent&)
{
    if (dragging) if (auto* prm = processor.apvts.getParameter ("scan")) prm->endChangeGesture();
    dragging = false;
}

void CanvasView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setImageResamplingQuality (Graphics::highResamplingQuality);   // when it is drawn 1 : 1 nothing is blurred
    g.drawImage (image, b, RectanglePlacement::stretchToFit);
    // REACT: the picture breathes - a soft glow with the loudness
    if (pulse > 0.01f) { g.setColour (Colours::white.withAlpha (jmin (0.18f, pulse * 0.22f))); g.fillRect (b); }

    // nothing on top of the picture: the line that reads it is invisible (drag up / down to move it)
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawRect (b, 1.0f);
}

//==============================================================================
ChoiceRow::ChoiceRow (RangedAudioParameter& p, StringArray n) : param (p), names (std::move (n))
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

int ChoiceRow::indexAt (int x) const { return jlimit (0, names.size() - 1, x * names.size() / jmax (1, getWidth())); }

void ChoiceRow::paint (Graphics& g)
{
    const float w = (float) getWidth() / (float) names.size();
    const int cur = current();
    g.setFont (FontOptions (13.0f).withStyle ("Bold"));
    for (int i = 0; i < names.size(); ++i)
    {
        const auto r = Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight());
        g.setColour (i == cur ? ink : (i == hover ? ink.withAlpha (0.7f) : dim));
        g.drawFittedText (names[i].toLowerCase(), r.toNearestInt(), Justification::centred, 1, 0.75f);
        if (i == cur) { g.setColour (hot); g.fillRect (r.getCentreX() - 10.0f, r.getBottom() - 3.0f, 20.0f, 2.0f); }
    }
}

void ChoiceRow::mouseMove (const MouseEvent& e) { hover = indexAt (e.x); repaint(); }

void ChoiceRow::mouseDown (const MouseEvent& e)
{
    const int i = indexAt (e.x);
    param.beginChangeGesture();
    param.setValueNotifyingHost (param.convertTo0to1 ((float) i));
    param.endChangeGesture();
    repaint();
}

//==============================================================================
PaletteRow::PaletteRow (SynesthesiaProcessor& p) : processor (p)
{
    setTooltip ("COLOURS: they paint the picture and set the mood - warm = major, cold blue = minor, purple = dreamy, green = open");
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void PaletteRow::paint (Graphics& g)
{
    const int n = canvas::paletteNames().size();
    const int cur = roundToInt (processor.apvts.getRawParameterValue ("palette")->load());
    const int style = roundToInt (processor.apvts.getRawParameterValue ("style")->load());
    const auto custom = processor.customColours();
    const float w = (float) getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const auto cs = canvas::paletteColours (i, style, custom);
        auto r = Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight()).reduced (3.0f, 4.0f);
        const float sw = r.getWidth() / 5.0f;
        for (int k = 0; k < 5; ++k) { g.setColour (col (cs[(size_t) k])); g.fillRect (r.getX() + sw * (float) k, r.getY(), sw + 0.5f, r.getHeight()); }
        g.setColour (i == cur ? ink : Colours::white.withAlpha (0.12f));
        g.drawRect (r.expanded (i == cur ? 2.0f : 0.0f), i == cur ? 2.0f : 1.0f);
    }
}

void PaletteRow::mouseDown (const MouseEvent& e)
{
    const int n = canvas::paletteNames().size();
    const int i = jlimit (0, n - 1, e.x * n / jmax (1, getWidth()));
    if (auto* prm = processor.apvts.getParameter ("palette"))
    {
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i)); prm->endChangeGesture();
    }
    repaint();
}

//==============================================================================
SynesthesiaEditor::SynesthesiaEditor (SynesthesiaProcessor& p) : processor (p)
{
    processor.editorOpen = true;
    addAndMakeVisible (presetBar);
    addAndMakeVisible (view);
    addAndMakeVisible (styles);
    addAndMakeVisible (palettes);

    for (auto* b : { &chordButton, &shapeButton, &surpriseButton })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff1b1d21));
        b->setColour (TextButton::buttonOnColourId, hot);
        b->setColour (TextButton::textColourOffId, ink);
        b->setColour (TextButton::textColourOnId, Colour (0xff1b0803));
        addAndMakeVisible (*b);
    }
    chordButton.setClickingTogglesState (true);
    chordButton.setTooltip ("MOOD CHORD: every key plays a chord - which one, the colours decide (warm = major, blue = minor, purple = maj7, green = sus2)");
    shapeButton.setTooltip ("NEW SHAPE: the same style and colours, a new shape (another \"cislo tvaru\")");
    shapeButton.onClick = [this]
    {
        if (auto* prm = processor.apvts.getParameter ("shape"))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) Random::getSystemRandom().nextInt (1000)));
    };
    surpriseButton.setTooltip ("SURPRISE: a new picture - style, shape, colours and look");
    surpriseButton.onClick = [this] { processor.surprise(); };

    struct T { cat::LineSlider* s; const char* tip; };
    const T ts[] = {
        { &warp, "WARP: how much the picture bends and flows (the shader's Vlnenie)" },
        { &detail, "DETAIL: fine detail, number of layers or lines - more detail = more overtones" },
        { &light, "LIGHT: the highlights - brighter picture, sharper sound" },
        { &scan, "SCAN: where the line reads the picture, top .. bottom (or drag on the picture)" },
        { &drift, "DRIFT: the line wanders by itself - the sound keeps changing" },
        { &motion, "MOTION: the picture moves (the generator's Rozhýbať) - and the sound moves with it" },
        { &tone, "TONE: the filter - dark .. bright (light colours open it more)" },
        { &attack, "ATTACK: how slowly a note fades in" },
        { &release, "RELEASE: how long a note fades out" },
        { &glide, "GLIDE: notes slide into each other" },
        { &width, "WIDTH: the two copies of every note drift apart, left and right (strong colours widen it more)" },
        { &space, "SPACE: a room around it" },
        { &react, "REACT: the picture breathes with the sound - louder = brighter and it moves faster" },
        { &output, "OUTPUT: the level" },
    };
    for (auto& t : ts) { t.s->setColours (ink.withAlpha (0.18f), hot); t.s->getSlider().setTooltip (t.tip); addAndMakeVisible (*t.s); }

    keys.setLowestVisibleKey (36);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, hot.withAlpha (0.8f));
    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xff1c1d21));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff3a3c42));
    keys.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff0f1012));
    keys.setColour (MidiKeyboardComponent::upDownButtonBackgroundColourId, Colour (0xff1a1a20));
    keys.setColour (MidiKeyboardComponent::upDownButtonArrowColourId, Colour (0xff8a8a94));
    keys.setColour (MidiKeyboardComponent::textLabelColourId, dim);
    addAndMakeVisible (keys);

    setSize (designW, designH);
    startTimerHz (30);
}

SynesthesiaEditor::~SynesthesiaEditor()
{
    stopTimer();
    processor.editorOpen = false;
}

void SynesthesiaEditor::timerCallback()
{
    view.update();
    const int st = styles.current(), pa = roundToInt (processor.apvts.getRawParameterValue ("palette")->load()), mo = processor.moodChord.load();
    if (st != lastStyle || pa != lastPalette) { lastStyle = st; lastPalette = pa; styles.repaint(); palettes.repaint(); }
    if (mo != lastMood) { lastMood = mo; repaint (0, 0, getWidth(), 60); }
}

void SynesthesiaEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (ink.withAlpha (0.9f));
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 18.0f, Font::plain));
    g.drawText ("synesthesia", 20, 18, 200, 26, Justification::centredLeft);
    // what the colours sound like right now
    g.setFont (FontOptions (13.0f));
    g.setColour (dim);
    g.drawText ("the colours sound", 210, 22, 140, 20, Justification::centredRight);
    g.setColour (hot);
    g.setFont (FontOptions (14.0f).withStyle ("Bold"));
    g.drawText (canvas::moodNames()[jlimit (0, 3, processor.moodChord.load())].toLowerCase(), 356, 22, 120, 20, Justification::centredLeft);
}

void SynesthesiaEditor::resized()
{
    presetBar.setBounds (getWidth() - 380, 14, 360, 34);
    view.setBounds (20, 60, 960, 420);
    styles.setBounds (20, 486, 960, 30);
    palettes.setBounds (20, 522, 560, 30);
    chordButton.setBounds (600, 524, 130, 28);
    shapeButton.setBounds (740, 524, 110, 28);
    surpriseButton.setBounds (860, 524, 120, 28);
    int x = 20;
    for (auto* s : { &warp, &detail, &light, &scan, &drift, &motion }) { s->setBounds (x, 566, 150, 40); x += 162; }
    x = 20;
    for (auto* s : { &tone, &attack, &release, &glide, &width, &space, &react, &output }) { s->setBounds (x, 614, 112, 40); x += 121; }
    keys.setBounds (20, 664, 960, 84);
}
