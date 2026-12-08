cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Grain-Cat: a granulator for any track - an 8 s memory, up to 160 grains, pitch, spray, reverse, freeze, feedback
cat_add_fx_plugin(GrainCat
    PRODUCT_NAME "Grain-Cat"
    PLUGIN_CODE  Grn1
    DESCRIPTION  "A granulator for any track: clouds, freeze, reverse, pitch, feedback"
    MIDI_IN
    CATEGORIES   Fx Delay
    SOURCES
        Source/GrainEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets GrainCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp juce::juce_audio_formats)
endforeach()
