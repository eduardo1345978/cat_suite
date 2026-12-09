// VstPresetExport: writes every factory preset of every Cat as a .vstpreset file, so Cubase shows them in its own
// preset browser (MediaBay, the preset field above the plug-in). Usage: VstPresetExport <outFolder> a.vst3 b.vst3 ...
// The files go to <outFolder>/Cat Suite/<Plug-in>/<Preset>.vstpreset - on Windows: Documents\VST3 Presets.
//
// A .vstpreset is: "VST3", version 1, the plug-in's class ID (32 hex chars), the offset of the chunk list,
// then the component state ("Comp") and the controller state ("Cont"), then the chunk list ("List").
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
using namespace juce;

static String classIdOf (const File& bundle)
{
    // moduleinfo.json (written by JUCE's VST3 helper) has the CID of the "Audio Module Class"
    const auto json = JSON::parse (bundle.getChildFile ("Contents/Resources/moduleinfo.json").loadFileAsString()
                                        .replace (",\n    }", "\n    }").replace (",\n  }", "\n  }").replace (",\n      ]", "\n      ]")
                                        .replace (",\n    ]", "\n    ]").replace (",\n  ]", "\n  ]").replace (",\n      }", "\n      }"));
    if (auto* classes = json["Classes"].getArray())
        for (auto& c : *classes)
            if (c["Category"].toString() == "Audio Module Class") return c["CID"].toString();
    return {};
}

static void writeLE (MemoryOutputStream& o, int64 v, int bytes) { for (int i = 0; i < bytes; ++i) o.writeByte ((char) ((v >> (8 * i)) & 0xff)); }

static bool writePreset (const File& f, const String& cid, const MemoryBlock& comp, const MemoryBlock& cont)
{
    MemoryOutputStream o;
    o.write ("VST3", 4);
    writeLE (o, 1, 4);
    o.write (cid.toRawUTF8(), 32);
    const int64 header = 4 + 4 + 32 + 8;
    const int64 listOffset = header + (int64) comp.getSize() + (int64) cont.getSize();
    writeLE (o, listOffset, 8);
    o.write (comp.getData(), comp.getSize());
    o.write (cont.getData(), cont.getSize());
    o.write ("List", 4);
    writeLE (o, cont.isEmpty() ? 1 : 2, 4);
    o.write ("Comp", 4); writeLE (o, header, 8); writeLE (o, (int64) comp.getSize(), 8);
    if (! cont.isEmpty()) { o.write ("Cont", 4); writeLE (o, header + (int64) comp.getSize(), 8); writeLE (o, (int64) cont.getSize(), 8); }
    f.getParentDirectory().createDirectory();
    return f.replaceWithData (o.getData(), o.getDataSize());
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::cout << "VstPresetExport <outFolder> plugin.vst3 ...\n"; return 1; }
    const File out (argv[1]);
    VST3PluginFormat fmt;
    int total = 0, fails = 0;
    for (int a = 2; a < argc; ++a)
    {
        const File bundle (argv[a]);
        const auto cid = classIdOf (bundle);
        OwnedArray<PluginDescription> types;
        fmt.findAllTypesForFile (types, bundle.getFullPathName());
        if (types.isEmpty() || cid.length() != 32) { std::cout << bundle.getFileName() << ": no class id / not loadable\n"; ++fails; continue; }
        String err;
        auto p = fmt.createInstanceFromDescription (*types[0], 48000.0, 512, err);
        if (! p) { std::cout << bundle.getFileName() << ": " << err << "\n"; ++fails; continue; }
        const auto name = types[0]->name;
        const auto folder = out.getChildFile ("Cat Suite").getChildFile (name);
        folder.deleteRecursively();
        int n = 0;
        for (int i = 0; i < p->getNumPrograms(); ++i)
        {
            p->setCurrentProgram (i);
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            const auto pn = p->getProgramName (i).trim();
            if (pn.isEmpty() || pn == "-") continue;
            MemoryBlock state; p->getStateInformation (state);
            auto xml = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            if (xml == nullptr) { ++fails; continue; }
            MemoryBlock comp, cont;
            if (auto* c = xml->getChildByName ("IComponent")) comp.fromBase64Encoding (c->getAllSubText());
            if (auto* c = xml->getChildByName ("IEditController")) cont.fromBase64Encoding (c->getAllSubText());
            if (comp.isEmpty()) { ++fails; continue; }
            const auto file = folder.getChildFile (File::createLegalFileName (pn) + ".vstpreset");
            if (! writePreset (file, cid, comp, cont)) { ++fails; continue; }
            ++n;
            // check: read the file back like Cubase would, load it into the plug-in, every knob must match
            StringArray want; for (auto* prm : p->getParameters()) want.add (prm->getCurrentValueAsText());
            MemoryBlock data; file.loadFileAsData (data);
            auto le = [&data] (size_t at, int bytes) { int64 v = 0; for (int b = 0; b < bytes; ++b) v |= (int64) (uint8) data[at + (size_t) b] << (8 * b); return v; };
            const auto listAt = (size_t) le (40, 8);
            const auto compAt = (size_t) le (listAt + 12, 8), compSize = (size_t) le (listAt + 20, 8);
            XmlElement x ("VST3PluginState");
            x.createNewChildElement ("IComponent")->addTextElement (MemoryBlock (data.begin() + compAt, compSize).toBase64Encoding());
            if (! cont.isEmpty()) x.createNewChildElement ("IEditController")->addTextElement (cont.toBase64Encoding());
            p->setCurrentProgram ((i + 1) % p->getNumPrograms());
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            MemoryBlock back; AudioProcessor::copyXmlToBinary (x, back);
            p->setStateInformation (back.getData(), (int) back.getSize());
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            int wrong = 0; String first;
            for (int k = 0; k < want.size(); ++k)
            {
                auto* prm = p->getParameters()[k];
                const auto nm = prm->getName (30);
                if (nm.startsWith ("MIDI CC") || nm == "Bypass" || nm.startsWithIgnoreCase ("Program")) continue;
                if (prm->getCurrentValueAsText() != want[k]) { if (wrong++ == 0) first = nm + " " + want[k] + " -> " + prm->getCurrentValueAsText(); }
            }
            if (wrong > 0) { ++fails; std::cout << "   " << pn << ": " << wrong << " knob(s) differ after loading the file (" << first << ")\n"; }
        }
        std::cout << name << ": " << n << " presets\n";
        total += n;
    }
    std::cout << "TOTAL " << total << " presets, " << fails << " failed\n";
    return fails > 0 ? 1 : 0;
}
