cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Meow-Cat: every key is a cat. A formant voice (a little throat and three moving resonances) sings
# meows, mews, mrrps, yowls, purrs and hisses at the pitch you play - from a kitten to a lion, alone or as a choir
cat_add_synth_plugin(MeowCat
    PRODUCT_NAME "Meow-Cat"
    PLUGIN_CODE  Meo1
    DESCRIPTION  "Every key is a cat: meows, mews, mrrps, yowls, purrs and hisses at any pitch - kitten to lion, solo or a whole choir"
    CATEGORIES   Instrument Synth
    SOURCES
        Source/MeowEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
