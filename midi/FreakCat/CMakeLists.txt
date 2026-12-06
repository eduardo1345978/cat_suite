cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Freak-Cat: a remote and a brain for the Arturia MicroFreak - every knob on screen (both ways), random / spicy,
# morph between two sounds, three slow modulators. MIDI out to the MicroFreak.
cat_add_midi_plugin(FreakCat
    PRODUCT_NAME "Freak-Cat"
    PLUGIN_CODE  Frk1
    DESCRIPTION  "Remote and brain for the Arturia MicroFreak: editor, random, morph, modulators"
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
