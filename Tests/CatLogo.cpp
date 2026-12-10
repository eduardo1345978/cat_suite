// CatLogo: draws Chord-Cat's cat (the original Cat Suite kitty with headphones) as a transparent PNG.
// CatLogo out.png [size] [bodyColour hex]
#include <juce_gui_basics/juce_gui_basics.h>
#include "CatVisualizer.h"
#include "MidiScheduler.h"
#include <iostream>
using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const int size = argc > 2 ? String (argv[2]).getIntValue() : 512;
    cat::NoteMonitor monitor;
    cat::CatVisualizer cv (monitor, [] { return 0.0; }, [] { return false; }, cat::CatStyle::Chord);
    cv.setShowRings (false);
    if (argc > 3) cv.setBodyColour (Colour::fromString ("ff" + String (argv[3])));
    cv.setSize (size, size);
    Image img (Image::ARGB, size, size, true);
    { Graphics g (img); cv.paintEntireComponent (g, true); }
    File out (argv[1]); out.deleteFile();
    if (auto os = out.createOutputStream()) PNGImageFormat().writeImageToStream (img, *os);
    std::cout << "wrote " << out.getFullPathName() << "\n";
    return 0;
}
