cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Bounce-Cat: every key drops a ball; every bounce plays a note (wood, glass, bell, pluck).
# The bounces come faster and faster as the ball loses height - physics as a sequencer.
cat_add_synth_plugin(BounceCat
    PRODUCT_NAME "Bounce-Cat"
    PLUGIN_CODE  Bnc1
    DESCRIPTION  "Every key drops a ball: each bounce plays a note, faster and faster - physics as a sequencer"
    CATEGORIES   Instrument Synth
    SOURCES
        Source/BounceEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
