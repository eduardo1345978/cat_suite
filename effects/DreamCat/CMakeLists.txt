cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Dream-Cat: listens, remembers your playing in grains, and dreams new variations of it (a Markov chain of grains)
cat_add_fx_plugin(DreamCat
    MIDI_IN
    PRODUCT_NAME "Dream-Cat"
    PLUGIN_CODE  Drm1
    DESCRIPTION  "Listens, remembers and dreams: stitches your own playing into new variations, and fills the silence when you stop"
    CATEGORIES   "Fx;Delay"
    SOURCES
        Source/DreamEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
