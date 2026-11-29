cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Pinball-Cat: music from a pinball table - balls bounce off bumpers, every bumper a note of the scale (or your chord),
# the flippers kick on the beat; the physics runs in the audio, in time with the DAW; the notes also go out as MIDI
cat_add_synth_plugin(PinballCat
    PRODUCT_NAME "Pinball-Cat"
    PLUGIN_CODE  Pnb1
    DESCRIPTION  "Music from a pinball table: balls hit bumpers, every bumper is a note, the flippers kick on the beat"
    MIDI_OUT
    SOURCES
        Source/PinballEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets PinballCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
