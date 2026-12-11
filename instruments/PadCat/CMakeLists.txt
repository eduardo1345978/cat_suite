cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Pad-Cat: a pad synth with soul - morphing unison stack, an air layer (glass, choir, breath), a filter that blooms,
# per-voice analogue drift, warmth, ensemble chorus and a big soft room. Four moods: warm, glass, dark, dreamy.
cat_add_synth_plugin(PadCat
    PRODUCT_NAME "Pad-Cat"
    PLUGIN_CODE  Pad1
    DESCRIPTION  "A pad synth with soul: warm, glass, dark and dreamy pads that are never quite the same twice"
    SOURCES
        Source/PadEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
