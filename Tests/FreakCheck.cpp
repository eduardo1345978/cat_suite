// FreakCheck: what Freak-Cat sends to the MicroFreak (no hardware needed).
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#include "../midi/FreakCat/Source/PluginProcessor.h"
using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static int fails = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "ok   " : "FAIL ") << what << "\n"; if (! ok) ++fails; }

int main()
{
    ScopedJuceInitialiser_GUI init;
    std::unique_ptr<AudioProcessor> base (createPluginFilter());
    auto* p = dynamic_cast<FreakCatProcessor*> (base.get());
    if (p == nullptr) { std::cout << "FAIL not Freak-Cat\n"; return 1; }
    const double sr = 48000.0; const int bs = 480;   // 10 ms blocks
    p->setPlayConfigDetails (0, 2, sr, bs);
    p->prepareToPlay (sr, bs);
    AudioBuffer<float> buf (2, bs);
    auto run = [&] (MidiBuffer in) { p->processBlock (buf, in); return in; };
    auto ccs = [] (const MidiBuffer& m, int cc) { std::vector<int> v; for (auto e : m) { auto x = e.getMessage(); if (x.isController() && x.getControllerNumber() == cc) v.push_back (x.getControllerValue()); } return v; };
    auto count = [] (const MidiBuffer& m) { int c = 0; for (auto e : m) if (e.getMessage().isController()) ++c; return c; };

    // 1) the first block sends the whole sound: 18 controls
    auto m = run ({});
    check (count (m) == 18, "first block sends all 18 controls (got " + String (count (m)) + ")");
    check (ccs (m, 23).size() == 1 && ccs (m, 23)[0] == roundToInt (0.7f * 127), "cutoff default 0.7 -> CC23 = 89");
    check (ccs (m, 9).size() == 1 && ccs (m, 9)[0] == 6, "oscillator type Basic Waves -> CC9 = 6 (inside 0..11)");

    // 2) nothing changes -> nothing is sent
    m = run ({});
    check (count (m) == 0, "no change = nothing sent (got " + String (count (m)) + ")");

    // 3) turn the cutoff -> exactly one CC23
    p->apvts.getParameter ("cutoff")->setValueNotifyingHost (0.25f);
    m = run ({});
    check (count (m) == 1 && ccs (m, 23).size() == 1 && ccs (m, 23)[0] == 32, "cutoff 0.25 -> one CC23 = 32");

    // 4) oscillator type Wavetable -> CC9 = 19 (accepted range 16..22)
    p->apvts.getParameter ("type")->setValueNotifyingHost (p->apvts.getParameter ("type")->convertTo0to1 (2.0f));
    m = run ({});
    check (ccs (m, 9).size() == 1 && ccs (m, 9)[0] == 19, "type Wavetable -> CC9 = 19");

    // 5) the MicroFreak turns its resonance: it comes in, is NOT sent back, and nothing else is sent
    MidiBuffer in; in.addEvent (MidiMessage::controllerEvent (1, 83, 100), 0);
    m = run (in);
    check (ccs (m, 83).empty() && count (m) == 0, "incoming CC83 is not echoed back");
    // the MicroFreak sends 87 for Bass: we must read it as Bass (13), not SawX
    check (freak::ccToType (87) == 13 && freak::ccToType (93) == 14 && freak::ccToType (81) == 21, "type read-back: 87 = Bass, 93 = SawX, 81 = Vocoder");
    check (freak::typeToCc (13) == 80 && freak::typeToCc (21) == 124, "type send: Bass = 80, Vocoder = 124");

    // 6) a modulator on Timbre: values move, but never more than one CC per 8 ms
    p->apvts.getParameter ("m1tgt")->setValueNotifyingHost (p->apvts.getParameter ("m1tgt")->convertTo0to1 (2.0f));      // Timbre
    p->apvts.getParameter ("m1shape")->setValueNotifyingHost (0.0f);                                                       // sine
    p->apvts.getParameter ("m1rate")->setValueNotifyingHost (p->apvts.getParameter ("m1rate")->convertTo0to1 (2.0f));
    p->apvts.getParameter ("m1depth")->setValueNotifyingHost (p->apvts.getParameter ("m1depth")->convertTo0to1 (1.0f));
    int sent = 0, lo = 127, hi = 0;
    for (int b = 0; b < 100; ++b) { m = run ({}); for (int v : ccs (m, 12)) { ++sent; lo = jmin (lo, v); hi = jmax (hi, v); } }
    check (sent > 20 && sent <= 100, "modulated Timbre: " + String (sent) + " CCs in 1 s (<= 1 per 10 ms block)");
    check (hi - lo > 80, "modulated Timbre sweeps " + String (lo) + " .. " + String (hi));

    // 7) morph: A = cutoff 0.2, B = cutoff 1.0, morph 0.5 -> about 76
    p->apvts.getParameter ("m1depth")->setValueNotifyingHost (0.5f);    // modulator off (depth 0)
    p->apvts.getParameter ("cutoff")->setValueNotifyingHost (0.2f); run ({});
    p->setMorph (false);
    p->apvts.getParameter ("cutoff")->setValueNotifyingHost (1.0f); run ({});
    p->setMorph (true);
    p->apvts.getParameter ("morphon")->setValueNotifyingHost (1.0f);
    p->apvts.getParameter ("morph")->setValueNotifyingHost (0.5f);
    m = run ({});
    check (ccs (m, 23).size() == 1 && std::abs (ccs (m, 23)[0] - 76) <= 1, "morph 50 % between cutoff 0.2 and 1.0 -> CC23 = " + String (ccs (m, 23).empty() ? -1 : ccs (m, 23)[0]));

    // 8) notes go through on the chosen channel
    p->apvts.getParameter ("channel")->setValueNotifyingHost (p->apvts.getParameter ("channel")->convertTo0to1 (3.0f));
    MidiBuffer notes; notes.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 10);
    m = run (notes);
    bool noteOk = false;
    for (auto e : m) if (e.getMessage().isNoteOn() && e.getMessage().getChannel() == 3) noteOk = true;
    check (noteOk, "a note goes through, on MIDI channel 3");

    // 9) SEND ALL
    p->sendAll();
    m = run ({});
    check (count (m) == 18, "SEND ALL sends 18 controls (got " + String (count (m)) + ")");

    std::cout << (fails == 0 ? "FREAK CHECK OK" : "FREAK CHECK FAILED") << "\n";
    return fails == 0 ? 0 : 1;
}
