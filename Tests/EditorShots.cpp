// EditorShots: opens each built Cat's own screen, as a DAW would, and photographs it - for checking how they all look.
//   EditorShots <out dir> <plugin.vst3>...   (needs an X display; uses ImageMagick's "import" for the photo)
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::cout << "EditorShots <out dir> <plugin.vst3>...\n"; return 1; }
    const File outDir (argv[1]);
    outDir.createDirectory();
    VST3PluginFormat fmt;
    for (int a = 2; a < argc; ++a)
    {
        OwnedArray<PluginDescription> types;
        fmt.findAllTypesForFile (types, argv[a]);
        if (types.isEmpty()) { std::cout << "cannot scan " << argv[a] << "\n"; continue; }
        String err;
        auto p = fmt.createInstanceFromDescription (*types[0], 48000.0, 512, err);
        if (p == nullptr) { std::cout << "cannot load " << argv[a] << ": " << err << "\n"; continue; }
        p->prepareToPlay (48000.0, 512);
        std::unique_ptr<AudioProcessorEditor> ed (p->createEditorIfNeeded());
        if (ed == nullptr) { std::cout << "no editor " << argv[a] << "\n"; continue; }
        DocumentWindow w (types[0]->name, Colours::black, 0, false);
        w.setUsingNativeTitleBar (false);
        w.setTitleBarHeight (0);
        w.setContentNonOwned (ed.get(), true);
        w.setTopLeftPosition (0, 0);
        w.setVisible (true);
        w.toFront (true);
        // let it draw (and process a little silence so meters settle)
        AudioBuffer<float> buf (jmax (2, p->getTotalNumOutputChannels()), 512);
        MidiBuffer midi;
        for (int i = 0; i < 40; ++i) { buf.clear(); p->processBlock (buf, midi); MessageManager::getInstance()->runDispatchLoopUntil (40); }
        const auto out = outDir.getChildFile (File (argv[a]).getFileNameWithoutExtension() + ".png");
        const String cmd = "import -window root -crop " + String (w.getWidth()) + "x" + String (w.getHeight()) + "+0+0 \"" + out.getFullPathName() + "\"";
        std::cout << types[0]->name << " " << w.getWidth() << "x" << w.getHeight() << (std::system (cmd.toRawUTF8()) == 0 ? " ok" : " FAILED") << "\n";
        w.setVisible (false);
        w.clearContentComponent();
        ed.reset();
        p->releaseResources();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    return 0;
}
