cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Drift-Cat: an ambient machine - an Eno-style loop generator, a 4-oscillator drone, 4 voice types,
# smear, shimmer, tape, lo-fi and a long room
cat_add_synth_plugin(DriftCat
    PRODUCT_NAME "Drift-Cat"
    PLUGIN_CODE  Dri1
    DESCRIPTION  "An ambient machine: loops that never repeat, drones, smear, shimmer, tape and a long room"
    SOURCES
        Source/DriftEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets DriftCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
