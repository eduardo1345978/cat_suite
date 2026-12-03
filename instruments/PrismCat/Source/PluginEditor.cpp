#include "PluginEditor.h"

using namespace juce;

/*  The look: one dark surface, one white glass crystal, one accent colour that only appears where sound is.
    Thin lines, small type, no decoration that does not show something you hear. */
namespace
{
    constexpr int W = 1100, H = 700;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff15161a);
    const Colour line    (0xff26282e);
    const Colour text    (0xffd9dbe0);
    const Colour dim     (0xff6c707a);
    const Colour accent  (0xff8fd3ff);

    float len (V3 v) { return std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z); }
    V3 norm (V3 v) { const float l = len (v); return l > 0 ? V3 (v.x / l, v.y / l, v.z / l) : v; }
    V3 cross (V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    /** Puts the points of a (convex) face in order around its centre. */
    std::vector<V3> ordered (std::vector<V3> pts)
    {
        V3 c; for (auto& p : pts) c = c + p;
        c = c * (1.0f / (float) pts.size());
        const V3 n = norm (c);
        const V3 a = norm (pts[0] - c), b = cross (n, a);
        std::sort (pts.begin(), pts.end(), [&] (V3 p, V3 q)
        {
            return std::atan2 (dot (p - c, b), dot (p - c, a)) < std::atan2 (dot (q - c, b), dot (q - c, a));
        });
        return pts;
    }

    /** Faces of the convex hull of points that all lie at the same distance: every plane that has all points on one side. */
    Solid hullOf (const std::vector<V3>& v, int perFace)
    {
        Solid s;
        const int n = (int) v.size();
        std::vector<std::vector<int>> seen;
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j)
                for (int k = j + 1; k < n; ++k)
                {
                    V3 nrm = cross (v[(size_t) j] - v[(size_t) i], v[(size_t) k] - v[(size_t) i]);
                    if (len (nrm) < 1.0e-4f) continue;
                    nrm = norm (nrm);
                    const float d = dot (nrm, v[(size_t) i]);
                    bool pos = false, neg = false;
                    std::vector<int> on;
                    for (int m = 0; m < n; ++m)
                    {
                        const float e = dot (nrm, v[(size_t) m]) - d;
                        if (std::abs (e) < 1.0e-3f) on.push_back (m);
                        else if (e > 0) pos = true; else neg = true;
                    }
                    if (pos && neg) continue;
                    if ((int) on.size() != perFace) continue;
                    if (std::find (seen.begin(), seen.end(), on) != seen.end()) continue;
                    seen.push_back (on);
                    std::vector<V3> pts;
                    for (int m : on) pts.push_back (v[(size_t) m]);
                    s.faces.push_back (ordered (pts));
                }
        return s;
    }

    std::array<Solid, 5> makeSolids()
    {
        const float phi = (1.0f + std::sqrt (5.0f)) * 0.5f;
        auto unit = [] (std::vector<V3> v) { for (auto& p : v) p = norm (p); return v; };
        std::vector<V3> tet { {1,1,1}, {1,-1,-1}, {-1,1,-1}, {-1,-1,1} };
        std::vector<V3> cube;
        for (int i = 0; i < 8; ++i) cube.push_back ({ (i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f });
        std::vector<V3> oct { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
        std::vector<V3> ico;
        for (float a : { -1.0f, 1.0f }) for (float b : { -phi, phi })
        {
            ico.push_back ({ 0, a, b }); ico.push_back ({ a, b, 0 }); ico.push_back ({ b, 0, a });
        }
        std::vector<V3> dod;
        for (float a : { -1.0f, 1.0f }) for (float b : { -1.0f, 1.0f }) for (float c : { -1.0f, 1.0f }) dod.push_back ({ a, b, c });
        for (float a : { -1.0f, 1.0f }) for (float b : { -1.0f, 1.0f })
        {
            dod.push_back ({ 0, a / phi, b * phi }); dod.push_back ({ a / phi, b * phi, 0 }); dod.push_back ({ b * phi, 0, a / phi });
        }
        return { hullOf (unit (tet), 3), hullOf (unit (cube), 4), hullOf (unit (oct), 3), hullOf (unit (dod), 5), hullOf (unit (ico), 3) };
    }
}


//==============================================================================
CrystalView::CrystalView (PrismCatProcessor& p) : processor (p), solids (makeSolids())
{
    setTooltip ("Drag left / right = turn the crystal (ANGLE), up / down = REFRACT. Double-click = reset.");
    setMouseCursor (MouseCursor::DraggingHandCursor);
    startTimerHz (40);
}

void CrystalView::themeChanged() { repaint(); }

void CrystalView::timerCallback()
{
    float total = 0.0f;
    for (int k = 0; k < prism::maxPartials; ++k)
    {
        const float t = processor.engine.uiLevels[(size_t) k].load();
        lv[(size_t) k] += (t - lv[(size_t) k]) * (t > lv[(size_t) k] ? 0.6f : 0.1f);
        total += lv[(size_t) k];
    }
    pulse += (jmin (1.0f, total * 0.3f) - pulse) * 0.2f;
    repaint();
}

void CrystalView::resized()
{
    centre = { getWidth() * 0.5f, getHeight() * 0.43f };
    radius = jmin (getWidth(), getHeight()) * 0.36f;
}

void CrystalView::setParam (const char* id, float value)
{
    if (auto* r = processor.apvts.getParameter (id))
        r->setValueNotifyingHost (jlimit (0.0f, 1.0f, value));
}

void CrystalView::mouseDown (const MouseEvent&)
{
    startAngle = processor.apvts.getParameter ("angle")->getValue();
    startRefract = processor.apvts.getParameter ("refract")->getValue();
    for (auto* id : { "angle", "refract" }) processor.apvts.getParameter (id)->beginChangeGesture();
}

void CrystalView::mouseDrag (const MouseEvent& e)
{
    float a = startAngle + (float) e.getDistanceFromDragStartX() / 600.0f;
    a -= std::floor (a);
    setParam ("angle", a);
    setParam ("refract", startRefract - (float) e.getDistanceFromDragStartY() / 300.0f);
}

void CrystalView::mouseUp (const MouseEvent&)
{
    for (auto* id : { "angle", "refract" }) processor.apvts.getParameter (id)->endChangeGesture();
}

void CrystalView::mouseDoubleClick (const MouseEvent&)
{
    for (auto* id : { "angle", "refract" })
        if (auto* r = processor.apvts.getParameter (id)) r->setValueNotifyingHost (r->getDefaultValue());
}

void CrystalView::drawSolid (Graphics& g, const Solid& s, float alpha, float yaw, float pitch, Point<float> c, float rad, bool)
{
    if (alpha <= 0.01f) return;
    const float cy = std::cos (yaw), sy = std::sin (yaw), cp = std::cos (pitch), sp = std::sin (pitch);
    auto rot = [&] (V3 p)
    {
        V3 a { p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy };
        return V3 { a.x, a.y * cp - a.z * sp, a.y * sp + a.z * cp };
    };
    auto project = [&] (V3 p)
    {
        const float k = 4.5f / (4.5f - p.z);
        return Point<float> (c.x + p.x * rad * k, c.y - p.y * rad * k);
    };

    struct F { Path path; float depth; V3 n; int index; };
    std::vector<F> faces;
    int index = 0;
    for (auto& face : s.faces)
    {
        F f; f.index = index++;
        V3 mid;
        bool first = true;
        for (auto& p : face)
        {
            const V3 r = rot (p);
            mid = mid + r;
            const auto q = project (r);
            if (first) f.path.startNewSubPath (q); else f.path.lineTo (q);
            first = false;
        }
        f.path.closeSubPath();
        mid = mid * (1.0f / (float) face.size());
        f.depth = mid.z;
        f.n = norm (mid);
        faces.push_back (std::move (f));
    }
    std::sort (faces.begin(), faces.end(), [] (const F& a, const F& b) { return a.depth < b.depth; });

    const V3 light = norm ({ -0.5f, 0.6f, 0.9f });
    const float dash[] { 3.0f, 4.0f };
    for (auto& f : faces)
    {
        const bool front = f.n.z > 0.0f;
        if (! front)
        {
            // the back edges: faint and dashed, like a technical drawing
            Path dashed;
            PathStrokeType (0.8f).createDashedStroke (dashed, f.path, dash, 2);
            g.setColour (text.withAlpha (alpha * 0.16f));
            g.fillPath (dashed);
            continue;
        }
        const int k = (f.index * 7) % prism::maxPartials;           // the partial this face plays
        const float level = jlimit (0.0f, 1.0f, lv[(size_t) k] * 1.6f);
        const float shade = jmax (0.0f, dot (f.n, light));
        // the glass: barely there; a face fills with the accent only while its partial sounds
        g.setColour (Colours::white.withAlpha (alpha * (0.02f + 0.05f * shade)));
        g.fillPath (f.path);
        if (level > 0.01f)
        {
            g.setColour (accent.withAlpha (alpha * 0.45f * level));
            g.fillPath (f.path);
        }
        g.setColour (text.withAlpha (alpha * (0.55f + 0.3f * shade)).interpolatedWith (accent, level * 0.8f));
        g.strokePath (f.path, PathStrokeType (1.0f, PathStrokeType::mitered));
    }
}

void CrystalView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float rot = processor.engine.rotation.load();
    const float shape = processor.p ("shape");
    const float pitch = 0.45f;

    // one soft light behind the crystal, only as strong as the sound
    if (pulse > 0.01f)
    {
        const float r = radius * 1.5f;
        g.setGradientFill (ColourGradient (accent.withAlpha (0.10f * pulse), centre, accent.withAlpha (0.0f), centre.translated (r, 0), true));
        g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (centre));
    }

    const int a = (int) std::floor (jlimit (0.0f, 4.0f, shape));
    const int bIdx = jmin (4, a + 1);
    const float mix = shape - (float) a;
    drawSolid (g, solids[(size_t) a], 1.0f - mix, rot, pitch, centre, radius, false);
    drawSolid (g, solids[(size_t) bIdx], mix, rot, pitch, centre, radius, false);

    // the spectrum: one thin line per partial, under the crystal
    const int facets = roundToInt (processor.p ("facets"));
    const float sw = 440.0f, base = b.getBottom() - 34.0f, top = 46.0f;
    const float x0 = centre.x - sw * 0.5f, step = sw / (float) prism::maxPartials;
    for (int k = 0; k < prism::maxPartials; ++k)
    {
        const float x = x0 + step * ((float) k + 0.5f);
        const float h = 3.0f + std::sqrt (jlimit (0.0f, 1.0f, lv[(size_t) k])) * top;
        g.setColour (k < facets ? (lv[(size_t) k] > 0.02f ? accent : dim.withAlpha (0.6f)) : line);
        g.fillRect (Rectangle<float> (x - 0.75f, base - h, 1.5f, h));
    }

    // the crystal's name
    static const char* names[] { "Tetrahedron", "Cube", "Octahedron", "Dodecahedron", "Icosahedron" };
    String label (names[mix < 0.5f ? a : bIdx]);
    if (mix > 0.05f && mix < 0.95f) label = String (names[a]) + " / " + names[bIdx];
    g.setColour (dim);
    g.setFont (FontOptions (11.0f));
    g.drawText (label.toUpperCase(), Rectangle<int> (0, (int) base + 10, getWidth(), 14), Justification::centred);
}

//==============================================================================
void SpectrumView::paint (Graphics&) {}

//==============================================================================
void PrismLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider&)
{
    // drawn like the crystal: thin lines only. A ring, tick marks, the value as an accent arc, a needle.
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = start + pos * (end - start);
    auto at = [c] (float a, float d) { return Point<float> (c.x + std::sin (a) * d, c.y - std::cos (a) * d); };

    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.setColour ((float) i / 10.0f <= pos + 0.001f ? text.withAlpha (0.55f) : line.brighter (0.2f));
        g.drawLine (Line<float> (at (a, r - 1.0f), at (a, r - (i % 5 == 0 ? 5.0f : 3.0f))), 1.0f);
    }
    Path arc; arc.addCentredArc (c.x, c.y, r - 8.0f, r - 8.0f, 0, start, ang, true);
    g.setColour (accent);
    g.strokePath (arc, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::butt));
    g.setColour (line.brighter (0.35f));
    g.drawEllipse (Rectangle<float> ((r - 12.0f) * 2, (r - 12.0f) * 2).withCentre (c), 1.0f);
    g.setColour (text);
    g.drawLine (Line<float> (at (ang, (r - 12.0f) * 0.25f), at (ang, r - 12.0f)), 1.5f);
}

//==============================================================================
cat::Knob* PrismCatEditor::add (const String& id, const String& caption, Colour)
{
    auto* k = knobs.add (new cat::Knob (processor.apvts, id, caption, &processor.midiLearn, accent));
    k->setTextColour (dim.brighter (0.5f));
    addAndMakeVisible (k);
    byId[id] = k;
    return k;
}

PrismCatEditor::PrismCatEditor (PrismCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (crystal);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (diceButton);
    diceButton.setTooltip ("DICE: a new crystal (pad, bell or keys). Undo brings the old one back.");
    diceButton.onClick = [this] { processor.randomise(); };

    // the 10 that shape the sound most
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> {
            { "shape", "CRYSTAL" }, { "refract", "REFRACT" }, { "cutoff", "CUTOFF" }, { "reso", "RESO" }, { "fenv", "F.ENV" },
            { "unison", "UNISON" }, { "drive", "DRIVE" }, { "sparkle", "SPARKLE" }, { "glow", "GLOW" }, { "space", "SPACE" } })
        add (id, cap, accent);
    // the details
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> {
            { "facets", "FACETS" }, { "clarity", "CLARITY" }, { "spin", "SPIN" }, { "depth", "LIGHT" }, { "body", "BODY" }, { "air", "AIR" },
            { "bloom", "BLOOM" }, { "damp", "DAMP" }, { "fdecay", "F.DECAY" }, { "attack", "ATTACK" }, { "decay", "DECAY" },
            { "sustain", "SUSTAIN" }, { "release", "RELEASE" }, { "echo", "ECHO" }, { "echotime", "TIME" }, { "level", "VOLUME" } })
        add (id, cap, accent);

    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffd4d6dc));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff1a1b20));
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.8f));
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.25f));
    keys.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff8a8d95));
    keys.setOctaveForMiddleC (4);
    keys.setLowestVisibleKey (36);
    addAndMakeVisible (keys);
    setSize (W, H);
}

PrismCatEditor::~PrismCatEditor() { setLookAndFeel (nullptr); }
void PrismCatEditor::setLook (int) {}

void PrismCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    // header
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("PRISM-CAT", 28, 20, 200, 22, Justification::left);
    // the control deck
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

    auto main = Rectangle<int> (40, 442, W - 80, 104);
    const int mw = main.getWidth() / 10;
    for (int i = 0; i < 10; ++i) knobs[i]->setBounds (main.removeFromLeft (mw).reduced (6, 0));
    auto small = Rectangle<int> (24, 552, W - 48, 94);
    const int sw = small.getWidth() / 16;
    for (int i = 10; i < 26; ++i) knobs[i]->setBounds (small.removeFromLeft (sw).reduced (2, 0));
    keys.setBounds (0, 650, W, 50);
}
