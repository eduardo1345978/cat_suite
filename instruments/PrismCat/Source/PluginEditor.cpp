#include "PluginEditor.h"

using namespace juce;

/*  The look: one dark surface, the object drawn in thin lines, one accent colour that only appears where it vibrates. */
namespace
{
    constexpr int W = 1280, H = 700;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff15161a);
    const Colour line    (0xff26282e);
    const Colour text    (0xffd9dbe0);
    const Colour dim     (0xff6c707a);
    const Colour accent  (0xff8fd3ff);
}

//==============================================================================
CrystalView::CrystalView (PrismCatProcessor& p) : processor (p)
{
    setTooltip ("Click = strike the object right there. Drag = turn it.");
    setMouseCursor (MouseCursor::CrosshairCursor);
    startTimerHz (40);
}

void CrystalView::resized()
{
    centre = { getWidth() * 0.5f, getHeight() * 0.47f };
    radius = jmin (getWidth(), getHeight()) * 0.33f;
}

void CrystalView::timerCallback()
{
    time += 1.0f / 40.0f;
    for (int k = 0; k < modal::maxModes; ++k)
    {
        const float t = processor.engine.modeLevel[(size_t) k].load();
        lv[(size_t) k] += (t - lv[(size_t) k]) * (t > lv[(size_t) k] ? 0.7f : 0.15f);
    }
    if (const int s = processor.engine.strikes.load(); s != lastStrikes)
    {
        lastStrikes = s;
        flash = 1.0f;
        flashNode = processor.engine.lastNode.load();
    }
    flash *= 0.88f;
    repaint();
}

CrystalView::Proj CrystalView::project (modal::P3 p) const
{
    const float a = yaw + dragYaw + time * 0.12f, b = pitch + dragPitch;
    const float ca = std::cos (a), sa = std::sin (a), cb = std::cos (b), sb = std::sin (b);
    const float x = p.x * ca + p.z * sa, z1 = -p.x * sa + p.z * ca;
    const float y = p.y * cb - z1 * sb, z = p.y * sb + z1 * cb;
    const float k = 4.5f / (4.5f - z);
    return { centre.x + x * radius * k, centre.y - y * radius * k, z };
}

void CrystalView::mouseDown (const MouseEvent&) { dragged = false; }

void CrystalView::mouseDrag (const MouseEvent& e)
{
    if (e.getDistanceFromDragStart() > 4) dragged = true;
    if (! dragged) return;
    yaw += (float) (e.getPosition().x - e.getMouseDownPosition().x) * 0.0f;   // keep the start
    dragYaw = (float) e.getDistanceFromDragStartX() * 0.01f;
    dragPitch = jlimit (-1.0f, 1.0f, (float) e.getDistanceFromDragStartY() * 0.01f);
}

void CrystalView::mouseUp (const MouseEvent& e)
{
    if (dragged)
    {
        yaw += dragYaw; pitch = jlimit (-1.2f, 1.2f, pitch + dragPitch);
        dragYaw = dragPitch = 0.0f;
        return;
    }
    const auto model = processor.engine.model();
    if (model == nullptr) return;
    // the nearest point on the front of the object
    int best = -1; float bestD = 1.0e9f;
    for (int i = 0; i < (int) model->nodes.size(); ++i)
    {
        const auto q = project (model->nodes[(size_t) i]);
        const float d = juce::square (q.x - (float) e.x) + juce::square (q.y - (float) e.y) - q.z * 400.0f;
        if (d < bestD) { bestD = d; best = i; }
    }
    if (best < 0) return;
    processor.engine.strikeAt (best, 0.85f);
    // POSITION follows: where in the sweep order this point is
    const auto it = std::find (model->order.begin(), model->order.end(), best);
    if (it != model->order.end())
        if (auto* prm = processor.apvts.getParameter ("position"))
            prm->setValueNotifyingHost ((float) std::distance (model->order.begin(), it) / (float) juce::jmax (1, (int) model->order.size() - 1));
}

void CrystalView::paint (Graphics& g)
{
    const auto model = processor.engine.model();
    if (model == nullptr) return;
    const auto& M = *model;
    const int n = (int) M.nodes.size();

    // how much every point vibrates now: sum over the modes of (how much the mode rings) x (how much this point moves in it)
    glow.assign ((size_t) n, 0.0f);
    float top = 1.0e-6f;
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int k = 0; k < modal::maxModes; ++k)
            if (lv[(size_t) k] > 1.0e-4f) s += lv[(size_t) k] * std::abs (M.at (i, k));
        glow[(size_t) i] = s;
        top = jmax (top, s);
    }
    const float total = jlimit (0.0f, 1.0f, top * 0.8f);

    // a soft light behind the object, only as strong as the sound
    if (total > 0.01f)
    {
        const float r = radius * 1.5f;
        g.setGradientFill (ColourGradient (accent.withAlpha (0.08f * total), centre, accent.withAlpha (0.0f), centre.translated (r, 0), true));
        g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (centre));
    }

    // the faces: back edges faint and dashed, front edges as thin white lines
    const float dash[] { 3.0f, 4.0f };
    struct F { Path p; float z; };
    std::vector<F> faces;
    for (auto& f : M.faces)
    {
        F face; face.z = 0.0f;
        for (size_t i = 0; i < f.size(); ++i)
        {
            const auto q = project (f[i]);
            if (i == 0) face.p.startNewSubPath (q.x, q.y); else face.p.lineTo (q.x, q.y);
            face.z += q.z;
        }
        face.p.closeSubPath();
        face.z /= (float) f.size();
        faces.push_back (std::move (face));
    }
    std::sort (faces.begin(), faces.end(), [] (const F& a, const F& b) { return a.z < b.z; });
    for (auto& f : faces)
    {
        if (f.z < 0.0f)
        {
            Path d; PathStrokeType (0.8f).createDashedStroke (d, f.p, dash, 2);
            g.setColour (text.withAlpha (0.15f));
            g.fillPath (d);
        }
        else
        {
            g.setColour (Colours::white.withAlpha (0.025f));
            g.fillPath (f.p);
            g.setColour (text.withAlpha (0.6f));
            g.strokePath (f.p, PathStrokeType (1.0f));
        }
    }

    // the net's points: a dot each, glowing as much as it vibrates
    for (int i = 0; i < n; ++i)
    {
        const auto q = project (M.nodes[(size_t) i]);
        const float v = jlimit (0.0f, 1.0f, glow[(size_t) i] / top) * total;
        const float front = q.z > 0.0f ? 1.0f : 0.35f;
        if (v > 0.03f)
        {
            const float r = 1.2f + 4.0f * v;
            g.setColour (accent.withAlpha (0.18f * v * front));
            g.fillEllipse (q.x - r * 2.2f, q.y - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (accent.withAlpha ((0.4f + 0.6f * v) * front));
            g.fillEllipse (q.x - r * 0.5f, q.y - r * 0.5f, r, r);
        }
        else
        {
            g.setColour (dim.withAlpha (0.35f * front));
            g.fillRect (q.x - 0.5f, q.y - 0.5f, 1.0f, 1.0f);
        }
    }

    // where it was struck: a ring that opens out and fades
    if (flash > 0.02f && flashNode >= 0 && flashNode < n)
    {
        const auto q = project (M.nodes[(size_t) flashNode]);
        const float r = 6.0f + (1.0f - flash) * 26.0f;
        g.setColour (Colours::white.withAlpha (flash * 0.9f));
        g.drawEllipse (q.x - r, q.y - r, r * 2, r * 2, 1.2f);
    }

    // what it is
    static const char* solids[] { "Tetrahedron", "Cube", "Octahedron", "Dodecahedron", "Icosahedron", "Sphere", "Ring" };
    String label = String (solids[jlimit (0, 6, M.shape.solid)]).toUpperCase();
    if (auto* m = processor.apvts.getParameter ("material")) label << "   /   " << m->getCurrentValueAsText().toUpperCase();
    g.setColour (dim);
    g.setFont (FontOptions (11.0f));
    g.drawText (label, getLocalBounds().removeFromBottom (26), Justification::centred);
}

//==============================================================================
void PrismLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider&)
{
    // drawn like the object: thin lines only. A ring, tick marks, the value as an accent arc, a needle.
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = start + pos * (end - start);
    auto at = [c] (float a, float d) { return Point<float> (c.x + std::sin (a) * d, c.y - std::cos (a) * d); };
    const float inner = jmax (4.0f, r - 12.0f);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.setColour ((float) i / 10.0f <= pos + 0.001f ? text.withAlpha (0.55f) : line.brighter (0.2f));
        g.drawLine (Line<float> (at (a, r - 1.0f), at (a, r - (i % 5 == 0 ? 5.0f : 3.0f))), 1.0f);
    }
    Path arc; arc.addCentredArc (c.x, c.y, inner + 4.0f, inner + 4.0f, 0, start, ang, true);
    g.setColour (accent);
    g.strokePath (arc, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::butt));
    g.setColour (line.brighter (0.35f));
    g.drawEllipse (Rectangle<float> (inner * 2, inner * 2).withCentre (c), 1.0f);
    g.setColour (text);
    g.drawLine (Line<float> (at (ang, inner * 0.25f), at (ang, inner)), 1.5f);
}

//==============================================================================
void PrismCatEditor::add (const char* id, const char* caption)
{
    auto* k = knobs.add (new cat::Knob (processor.apvts, id, caption, &processor.midiLearn, accent));
    k->setTextColour (dim.brighter (0.5f));
    addAndMakeVisible (k);
}

PrismCatEditor::PrismCatEditor (PrismCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (crystal);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (diceButton);
    diceButton.setTooltip ("DICE: a new object (shape, material, mallet). Undo brings the old one back.");
    diceButton.onClick = [this] { processor.randomise(); };

    // the 12 that matter most
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> {
            { "solid", "SHAPE" }, { "material", "MATERIAL" }, { "decay", "DECAY" }, { "damping", "DAMPING" }, { "hardness", "HARDNESS" },
            { "position", "POSITION" }, { "bow", "BOW" }, { "chime", "CHIME" }, { "warp", "WARP" }, { "lofi", "LO-FI" },
            { "space", "SPACE" }, { "tail", "TAIL" } })
        add (id, cap);
    mainCount = knobs.size();
    // shaping the object and the details
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> {
            { "width", "WIDTH" }, { "height", "HEIGHT" }, { "twist", "TWIST" }, { "dents", "DENTS" }, { "stiffness", "STIFF" },
            { "tune", "TUNE" }, { "imperfect", "IMPERF." }, { "velhard", "VEL>HARD" }, { "spread", "SPREAD" }, { "move", "MOVE" },
            { "strum", "STRUM" }, { "pressure", "PRESSURE" }, { "damper", "DAMPER" }, { "stereo", "STEREO" },
            { "echo", "ECHO" }, { "echotime", "TIME" }, { "level", "VOLUME" } })
        add (id, cap);

    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffd4d6dc));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff1a1b20));
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.8f));
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.25f));
    keys.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff8a8d95));
    keys.setOctaveForMiddleC (4);
    keys.setLowestVisibleKey (36);
    // dark keys, like the rest of the screen (a white keyboard glares under a dark panel)
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, juce::Colour (0xff1a1a20));
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, juce::Colour (0xff8a8a94));
    keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xff202026));
    keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff3c3c44));
    keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff111114));
    keys.setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colour (0xff8a8a94));
    addAndMakeVisible (keys);
    setSize (W, H);
}

PrismCatEditor::~PrismCatEditor() { setLookAndFeel (nullptr); }

void PrismCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("PRISM-CAT", 28, 20, 200, 22, Justification::left);
    g.setColour (surface);
    g.fillRect (0, 430, W, H - 430);
    g.setColour (line);
    g.drawHorizontalLine (430, 0.0f, (float) W);
}

void PrismCatEditor::resized()
{
    crystal.setBounds (0, 56, W, 374);
    presetBar.setBounds (W - 28 - 90 - 420, 16, 420, 30);
    diceButton.setBounds (W - 28 - 80, 16, 80, 30);
    auto main = Rectangle<int> (24, 442, W - 48, 104);
    const int mw = main.getWidth() / mainCount;
    for (int i = 0; i < mainCount; ++i) knobs[i]->setBounds (main.removeFromLeft (mw).reduced (6, 0));
    auto small = Rectangle<int> (12, 552, W - 24, 94);
    const int rest = knobs.size() - mainCount;
    const int sw = small.getWidth() / rest;
    for (int i = mainCount; i < knobs.size(); ++i) knobs[i]->setBounds (small.removeFromLeft (sw).reduced (1, 0));
    keys.setBounds (0, 650, W, 50);
}
