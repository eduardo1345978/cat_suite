cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Pulse-Cat: organic drums. Four analogue-style voices (kick, bass, snare, metal), each with its own clock;
# hits trigger other hits and envelopes bend other voices' pitch - a little rhythmic organism. Plus life and space.
cat_add_synth_plugin(PulseCat
    PRODUCT_NAME "Pulse-Cat"
    PLUGIN_CODE  Pls1
    DESCRIPTION  "Organic drums: four analogue voices with their own clocks that trigger and bend each other - a rhythmic organism"
    CATEGORIES   Instrument Drum
    SOURCES
        Source/PulseEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets PulseCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
