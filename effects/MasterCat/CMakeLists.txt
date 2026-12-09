cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Master-Cat: a mastering chain (EQ, 3-band dynamics, saturation, stereo, a true-peak limiter) with a loudness meter,
# and an assistant that LISTENs to the song, sets everything for a style and a loudness target, and explains why
cat_add_fx_plugin(MasterCat
    MIDI_IN
    PRODUCT_NAME "Master-Cat"
    PLUGIN_CODE  Mst1
    DESCRIPTION  "Mastering with an assistant: it listens, sets EQ, dynamics, width and loudness, and explains why"
    CATEGORIES   "Fx;Mastering"
    SOURCES
        Source/MasterDsp.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets MasterCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
