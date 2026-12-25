#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include <juce_graphics/juce_graphics.h>

/** The picture: 8 styles from the "Generátor abstraktných pozadí" (WebGL shaders), rewritten for the CPU.
    Every style is a function img(x, y) -> colour. The same function paints the screen and the scan line
    that becomes the sound. */
namespace canvas
{
struct Rgb { float r = 0, g = 0, b = 0; };

struct Look
{
    int style = 0, shape = 7;                 // shape = the "číslo tvaru" (seed)
    float warp = 0.5f, detail = 0.5f, light = 1.0f, time = 0.0f;
    std::array<Rgb, 5> c;                     // shadow, main, second, accent, light
};

const juce::StringArray& styleNames();
const juce::StringArray& paletteNames();      // "style colours", 8 sets, "custom"
std::array<Rgb, 5> styleColours (int style);
std::array<Rgb, 5> paletteColours (int palette, int style, const std::array<Rgb, 5>& custom);
std::array<Rgb, 5> randomPalette (juce::Random&);

/** Paints the picture into rgb (w * h, row 0 = top). */
void render (const Look&, int w, int h, std::vector<Rgb>& rgb);
/** Only rows y0 .. y1-1 of a w x h picture, into out (which holds the whole picture). */
void renderRows (const Look&, int w, int h, int y0, int y1, Rgb* out);
/** One line of the picture at height y (0 = top, 1 = bottom), n points from left to right. */
void renderRow (const Look&, float y, int n, std::vector<Rgb>& out);

/** Colours -> mood: which chord they sound like, how bright and how "wide". */
struct Mood { int chord = 0; float bright = 0.5f, colourful = 0.5f, hue = 0; };
Mood moodOf (const std::array<Rgb, 5>&);
const juce::StringArray& moodNames();         // Major, Minor, Dreamy (maj7), Open (sus2)
std::vector<int> moodChord (int mood);        // intervals above the played note
}
