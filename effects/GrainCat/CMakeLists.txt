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

# Grain-Cat Keys: the same granulator as an INSTRUMENT (Cubase: Add Instrument Track). Plays a loaded sample
# (or its built-in sound) from the keys; no audio input needed.
cat_add_synth_plugin(GrainKeys
    PRODUCT_NAME "Grain-Cat Keys"
    CATEGORIES   Instrument Sampler
    PLUGIN_CODE  Grk1
    DESCRIPTION  "Granular instrument: drop a sample, play it from the keys"
    SOURCES
        Source/GrainEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
cat_plugin_targets(_ktargets GrainKeys)
foreach(_t IN LISTS _ktargets)
    target_link_libraries(${_t} PRIVATE juce::juce_dsp juce::juce_audio_formats)
    target_compile_definitions(${_t} PRIVATE GRAINCAT_INSTRUMENT=1)
endforeach()
