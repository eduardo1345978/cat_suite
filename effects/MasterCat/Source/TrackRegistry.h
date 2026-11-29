#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>

/**
    The tracks for the MIX view: every Master-Cat set to TRACK (one on each track in the DAW) puts itself here.
    The Master-Cat on the master bus draws them as bubbles; dragging a bubble moves that track's own parameters
    (so the DAW sees and records it like any other knob).
    All the Master-Cats in one DAW are in the same program, so they can all see this one list.
*/
struct TrackNode
{
    juce::RangedAudioParameter* gain = nullptr;
    juce::RangedAudioParameter* pan = nullptr;
    juce::RangedAudioParameter* width = nullptr;
    juce::RangedAudioParameter* mute = nullptr;
    juce::RangedAudioParameter* solo = nullptr;
    juce::RangedAudioParameter* role = nullptr;  // TRACK or MASTER
    bool isTrack() const { return role != nullptr && role->getValue() > 0.5f; }
    std::atomic<float> level { 0.0f };          // how loud it plays now (0..1)
    std::atomic<float> bright { 0.5f };         // where its sound sits: 0 = deep / bassy .. 1 = bright (the bubble's colour)
    juce::SpinLock nameLock;
    juce::String name { "Track" };
    juce::Colour colour { 0xff36c5f0 };
    int id = 0;

    juce::String getName() { const juce::SpinLock::ScopedLockType sl (nameLock); return name; }
    void setName (const juce::String& n) { const juce::SpinLock::ScopedLockType sl (nameLock); name = n; }
};

class TrackRegistry
{
public:
    static TrackRegistry& get() { static TrackRegistry r; return r; }
    void add (TrackNode* n) { const juce::SpinLock::ScopedLockType sl (lock); n->id = ++nextId; nodes.push_back (n); }
    void remove (TrackNode* n) { const juce::SpinLock::ScopedLockType sl (lock); nodes.erase (std::remove (nodes.begin(), nodes.end(), n), nodes.end()); }
    /** calls f for every track (the list is locked meanwhile: keep f short) */
    template <typename F> void forEachTrack (F&& f)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto* n : nodes) if (n->isTrack()) f (*n);
    }
    /** (audio thread) is any track soloed? - never waits: if the list is busy it answers like last time */
    bool anySolo()
    {
        const juce::SpinLock::ScopedTryLockType tl (lock);
        if (! tl.isLocked()) return lastSolo.load();
        bool s = false;
        for (auto* n : nodes) if (n->isTrack() && n->solo != nullptr && n->solo->getValue() > 0.5f) s = true;
        lastSolo = s;
        return s;
    }

private:
    juce::SpinLock lock;
    std::vector<TrackNode*> nodes;
    int nextId = 0;
    std::atomic<bool> lastSolo { false };
};
