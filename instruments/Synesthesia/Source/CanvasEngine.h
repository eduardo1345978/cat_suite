#pragma once

#include <array>
#include <atomic>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "CanvasImage.h"

/** The sound: one line of the picture is one cycle of the wave (a wavetable).
    The painter thread turns the line into tables (one per octave, with fewer harmonics for high notes so
    nothing aliases) and hands them to the audio thread; the voices fade from the old table to the new one. */
namespace canvas
{
constexpr int tableSize = 2048, numMips = 10;

struct Table
{
    std::array<std::vector<float>, numMips> mip;   // mip[k] has harmonics up to what octave k can play cleanly
    Table() { for (auto& m : mip) m.assign ((size_t) tableSize + 1, 0.0f); }
};

/** Makes tables from a row of the picture. Lives on the painter thread (it has an FFT). */
class TableMaker
{
public:
    TableMaker();
    /** brightness of the row -> one cycle; colour shifts the phase of the harmonics a little (so colour changes the sound). */
    void make (const std::vector<Rgb>& row, Table& out, double sampleRate);

private:
    juce::dsp::FFT small { 9 }, big { 11 };          // 512 points in, 2048 out
    std::vector<float> a, b;
};

struct Settings
{
    float tone = 0.6f, attack = 0.02f, release = 0.6f, space = 0.3f, outDb = 0.0f, glide = 0.0f, width = 0.5f;
    bool chord = false;
    Mood mood;
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate);
    void noteOn (int note, float velocity, const Settings&);
    void noteOff (int note);
    void allOff();
    void process (juce::AudioBuffer<float>&, int start, int num, const Settings&);

    /** the painter hands over a new table (copy, then flip): call from the painter thread only */
    Table& tableToFill();
    void publish();
    double getSampleRate() const { return sr; }

    std::atomic<float> level { 0.0f };   // how loud it is (the picture reacts to it)
    std::atomic<int> voicesOn { 0 };

private:
    struct Voice
    {
        int note = -1, root = -1;
        bool on = false, releasing = false, attacking = true;
        float freq = 440, target = 440, vel = 1, env = 0, pan = 0;
        double phase[2] {};
        float detune = 0;
        float lp1 = 0, lp2 = 0, bp = 0, lpR1 = 0, lpR2 = 0;
        uint64_t age = 0;
    };
    float readTable (const Table&, int mip, double phase) const;
    void start (int note, int root, float vel, float pan, const Settings&);

    double sr = 44100;
    std::array<Voice, 24> voices;
    uint64_t ageCounter = 0;
    float lastFreq = 0;

    std::array<Table, 3> slots;
    std::atomic<int> pending { -1 }, inUse { 0 };   // inUse: bit mask of the slots the audio thread reads
    int cur = 0, prev = 0, fillSlot = 1;
    float fade = 1;                                 // 0 = still old table, 1 = new one

    juce::Reverb reverb;
    juce::Reverb::Parameters revParams;
    float lvl = 0;
};
}
