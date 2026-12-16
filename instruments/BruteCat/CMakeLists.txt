cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cat_shared)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../Shared ${CMAKE_BINARY_DIR}/Shared)
endif()

# Brute-Cat: an 8-voice drum machine - 18 synth engines blended with a 4-mode sampler, drive, filter and sends per voice,
# a deep step sequencer (velocity, probability, ratchets, pitch, nudge, per-lane length and rate, swing, 8 patterns, euclid,
# DICE in 7 styles), a BRUTAL master (OTT-style squash, saturation, clipper, pump) and performance effects.
cat_add_synth_plugin(BruteCat
    MIDI_OUT
    PRODUCT_NAME "Brute-Cat"
    CATEGORIES   Instrument Drum
    PLUGIN_CODE  Brt1
    DESCRIPTION  "A brutal drum machine: 8 voices of synth and sampler, a deep sequencer, DICE in 7 styles, a crushing master"
    SOURCES
        Source/BruteVoice.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
set(_res ${CMAKE_CURRENT_SOURCE_DIR}/../FxCat/Resources)
juce_add_binary_data(BruteBank HEADER_NAME BruteBank.h NAMESPACE BruteBank SOURCES
    ${_res}/real_kick.raw ${_res}/real_gabber.raw ${_res}/real_hooves.raw ${_res}/real_voice.raw ${_res}/real_cat.raw
    ${_res}/real_pig.raw ${_res}/real_elephant.raw ${_res}/real_dog.raw ${_res}/real_grunt.raw ${_res}/real_purr.raw)
set_target_properties(BruteBank PROPERTIES POSITION_INDEPENDENT_CODE ON)
# the REAL KIT: real drums from the CC0 Versilian Community Sample Library (tools/brutecat_kit.py makes these)
file(GLOB _kit ${CMAKE_CURRENT_SOURCE_DIR}/Kit/*.raw)
juce_add_binary_data(BruteKitData HEADER_NAME BruteKit.h NAMESPACE BruteKitData SOURCES ${_kit})
set_target_properties(BruteKitData PROPERTIES POSITION_INDEPENDENT_CODE ON)
cat_plugin_targets(_targets BruteCat)
foreach(_t IN LISTS _targets)
    target_link_libraries(${_t} PRIVATE juce::juce_audio_formats BruteBank BruteKitData)
endforeach()
