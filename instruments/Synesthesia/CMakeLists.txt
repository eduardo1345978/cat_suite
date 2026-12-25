cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Synesthesia (hearing colours): plays a picture. 8 styles from the abstract background generator; a scan line reads the picture
# and its brightness becomes the wave; the colours are the mood (chord, brightness, width); the picture breathes with the sound.
cat_add_synth_plugin(Synesthesia
    PRODUCT_NAME "Synesthesia"
    PLUGIN_CODE  Cnv1
    DESCRIPTION  "Plays a picture: a scan line reads an abstract picture and turns it into sound - the colours set the mood"
    CATEGORIES   Instrument Synth
    SOURCES
        Source/CanvasImage.cpp
        Source/CanvasEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_targets Synesthesia)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp)
endforeach()
