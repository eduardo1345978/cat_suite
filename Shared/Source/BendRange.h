#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace cat
{
/** PITCH BEND RANGE: how far the pitch wheel bends (2, 7, 12 or 24 semitones up and down). One parameter, "bendRange". */
inline void addBendRange (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "bendRange", 1 }, "Bend Range",
                                                              juce::StringArray { "2 st", "7 st", "12 st", "24 st" }, 0));
}

inline float bendRangeSemis (const juce::AudioProcessorValueTreeState& state)
{
    static const float ranges[] { 2.0f, 7.0f, 12.0f, 24.0f };
    if (auto* v = state.getRawParameterValue ("bendRange")) return ranges[juce::jlimit (0, 3, juce::roundToInt (v->load()))];
    return 2.0f;
}
} // namespace cat
